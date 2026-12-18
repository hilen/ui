use std::ops::Range;

use super::model::{Block, Item, Styled};

const BARS: [char; 9] = ['│', '┃', '║', '╎', '╏', '┆', '┇', '┊', '┋'];

const RULES: [char; 9] = ['─', '━', '═', '┄', '┅', '┈', '┉', '╌', '╍'];

type Rows = Vec<Vec<Vec<Range<usize>>>>;

pub(super) fn real_tables(blocks: Vec<Block>) -> Vec<Block> {
    blocks
        .into_iter()
        .map(|block| match block {
            Block::Code { language, text } => match rows_of(&text) {
                Some(rows) => table(&rows, |pieces| plain(&text, pieces)),
                None => Block::Code { language, text },
            },
            Block::Paragraph(styled) => match rows_of(&styled.text) {
                Some(rows) => table(&rows, |pieces| styled.pieces(pieces)),
                None => Block::Paragraph(styled),
            },
            Block::Quote(blocks) => Block::Quote(real_tables(blocks)),
            Block::List(items) => Block::List(
                items
                    .into_iter()
                    .map(|item| Item {
                        marker: item.marker,
                        blocks: real_tables(item.blocks),
                    })
                    .collect(),
            ),
            other => other,
        })
        .collect()
}

fn table(rows: &Rows, cell: impl Fn(&[Range<usize>]) -> Styled) -> Block {
    let mut rows = rows.iter().map(|row| row.iter().map(|pieces| cell(pieces)).collect::<Vec<_>>());
    let head = rows.next().unwrap_or_default();
    Block::Table {
        head,
        rows: rows.collect(),
    }
}

fn plain(text: &str, pieces: &[Range<usize>]) -> Styled {
    let words: Vec<&str> = pieces.iter().map(|range| &text[range.clone()]).collect();
    Styled::plain(&words.join(" "))
}

fn rows_of(text: &str) -> Option<Rows> {
    let lines: Vec<(usize, &str)> = lines_of(text)
        .map(|(start, line)| {
            let trimmed = line.trim_start();
            (start + line.len() - trimmed.len(), trimmed.trim_end())
        })
        .collect();
    let first = lines.iter().position(|(_, line)| !line.is_empty())?;
    let last = lines.iter().rposition(|(_, line)| !line.is_empty())?;
    let lines = &lines[first..=last];
    if !is_rule(lines[0].1) || !is_rule(lines[lines.len() - 1].1) {
        return None;
    }

    let mut rows: Rows = Vec::new();
    let mut row: Vec<Vec<Range<usize>>> = Vec::new();
    let mut columns = None;
    for &(start, line) in lines {
        if is_rule(line) {
            if !row.is_empty() {
                rows.push(std::mem::take(&mut row));
            }
            continue;
        }
        let cells = cells_of(start, line)?;
        if *columns.get_or_insert(cells.len()) != cells.len() {
            return None;
        }
        if row.is_empty() {
            row = vec![Vec::new(); cells.len()];
        }
        for (pieces, cell) in row.iter_mut().zip(cells) {
            if !cell.is_empty() {
                pieces.push(cell);
            }
        }
    }
    (columns? >= 2 && !rows.is_empty()).then_some(rows)
}

fn lines_of(text: &str) -> impl Iterator<Item = (usize, &str)> {
    let mut start = 0;
    text.split('\n').map(move |line| {
        let at = start;
        start += line.len() + 1;
        (at, line)
    })
}

fn is_rule(line: &str) -> bool {
    line.chars().any(|char| RULES.contains(&char))
        && line.chars().all(|char| char == ' ' || is_box_char(char))
}

fn is_box_char(char: char) -> bool {
    ('\u{2500}'..='\u{257F}').contains(&char)
}

fn cells_of(start: usize, line: &str) -> Option<Vec<Range<usize>>> {
    let first = line.chars().next()?;
    let last = line.chars().next_back()?;
    if !BARS.contains(&first) || !BARS.contains(&last) || line.len() <= first.len_utf8() {
        return None;
    }
    let mut cells = Vec::new();
    let mut cell_start = first.len_utf8();
    for (index, char) in line.char_indices().skip(1) {
        if BARS.contains(&char) {
            let piece = &line[cell_start..index];
            let lead = piece.len() - piece.trim_start().len();
            let trimmed = piece.trim();
            let from = start + cell_start + lead;
            cells.push(from..from + trimmed.len());
            cell_start = index + char.len_utf8();
        }
    }
    Some(cells)
}
