use std::mem::take;

use linkify::{LinkFinder, LinkKind};
use pulldown_cmark::{CodeBlockKind, Event, Options, Parser, Tag, TagEnd, TextMergeStream};

use super::{
    box_table::real_tables,
    link_host::outside_host,
    model::{Block, Face, Item, Kind, Link, Marker, Span, Style, Styled},
};
use super::is_safe_link;

pub(crate) const COPY_ROOM: char = '\u{2003}';

#[derive(Clone, Copy, Default)]
pub(crate) struct Reading<'a> {
    pub keeps_line_breaks: bool,
    pub copy_rooms:        bool,
    pub hosts_but:         Option<&'a str>,
    pub box_tables:        bool,
}

pub(crate) fn read(text: &str, reading: Reading) -> Vec<Block> {
    let options = Options::ENABLE_TABLES | Options::ENABLE_STRIKETHROUGH | Options::ENABLE_TASKLISTS;
    let options = options | Options::ENABLE_MATH;
    let mut builder = Builder {
        copy_rooms: reading.copy_rooms,
        soft_break: if reading.keeps_line_breaks { "\n" } else { " " },
        hosts_but: reading.hosts_but.map(str::to_owned),
        ..Builder::default()
    };
    for event in TextMergeStream::new(Parser::new_ext(text, options)) {
        builder.event(event);
    }
    let blocks = builder.finish();
    if reading.box_tables {
        real_tables(blocks)
    } else {
        blocks
    }
}

pub(crate) const MAX_NESTING: usize = 16;

enum Frame {
    Quote(Vec<Block>),
    List {
        next:  Option<u64>,
        items: Vec<Item>,
    },
    Item {
        marker: Marker,
        blocks: Vec<Block>,
    },
}

#[derive(Default)]
struct Table {
    head: Vec<Styled>,
    rows: Vec<Vec<Styled>>,
    row:  Vec<Styled>,
}

#[derive(Default)]
struct Depth {
    bold:   u32,
    italic: u32,
    strike: u32,
    link:   u32,
}

#[derive(Default)]
struct Builder {
    root:         Vec<Block>,
    frames:       Vec<Frame>,
    inline:       Option<Styled>,
    depth:        Depth,
    link:         Option<(usize, String)>,
    dropped_link: bool,
    heading:      Option<u8>,
    code:         Option<(String, String)>,
    table:        Option<Table>,
    soft_break:   &'static str,
    copy_rooms:   bool,
    too_deep:     usize,
    hosts_but:    Option<String>,
}

impl Builder {
    fn nesting(&self) -> usize {
        self.frames
            .iter()
            .filter(|frame| matches!(frame, Frame::Quote(_) | Frame::List { .. }))
            .count()
    }

    fn event(&mut self, event: Event) {
        match event {
            Event::Start(tag) => self.start(tag),
            Event::End(tag) => self.end(tag),
            Event::Text(text) => match &mut self.code {
                Some((_, code)) => code.push_str(&text),
                None => self.text(&text, false),
            },
            Event::Code(text) => self.text(&text, true),
            Event::Html(text) | Event::InlineHtml(text) => self.text(&text, false),
            Event::SoftBreak => self.text(self.soft_break, false),
            Event::HardBreak => self.text("\n", false),
            Event::Rule => {
                self.flush();
                self.push(Block::Rule);
            }
            Event::TaskListMarker(done) => {
                if let Some(Frame::Item { marker, .. }) = self.frames.last_mut() {
                    *marker = Marker::Task(done);
                }
            }
            Event::InlineMath(source) => self.math(&source, false),
            Event::DisplayMath(source) => self.math(&source, true),
            Event::FootnoteReference(_) => {}
        }
    }

    fn start(&mut self, tag: Tag) {
        match tag {
            Tag::Paragraph => {
                self.flush();
                self.inline = Some(Styled::default());
            }
            Tag::Heading { level, .. } => {
                self.flush();
                self.heading = Some(level as u8);
                self.inline = Some(Styled::default());
            }
            Tag::BlockQuote(_) | Tag::List(_) if self.nesting() >= MAX_NESTING => {
                self.flush();
                self.too_deep += 1;
            }
            Tag::Item if self.too_deep > 0 => self.flush(),
            Tag::BlockQuote(_) => {
                self.flush();
                self.frames.push(Frame::Quote(Vec::new()));
            }
            Tag::List(next) => {
                self.flush();
                self.frames.push(Frame::List {
                    next,
                    items: Vec::new(),
                });
            }
            Tag::Item => {
                let marker = match self.frames.last_mut() {
                    Some(Frame::List { next: Some(next), .. }) => {
                        let number = *next;
                        *next += 1;
                        Marker::Number(number)
                    }
                    _ => Marker::Bullet,
                };
                self.frames.push(Frame::Item {
                    marker,
                    blocks: Vec::new(),
                });
            }
            Tag::CodeBlock(kind) => {
                self.flush();
                let language = match kind {
                    CodeBlockKind::Fenced(info) => {
                        info.split_whitespace().next().unwrap_or_default().to_string()
                    }
                    CodeBlockKind::Indented => String::new(),
                };
                self.code = Some((language, String::new()));
            }
            Tag::Table(_) => {
                self.flush();
                self.table = Some(Table::default());
            }
            Tag::TableCell => self.inline = Some(Styled::default()),
            Tag::Strong => self.depth.bold += 1,
            Tag::Emphasis => self.depth.italic += 1,
            Tag::Strikethrough => self.depth.strike += 1,
            Tag::Link { dest_url, .. } if !is_safe_link(&dest_url) => {
                self.dropped_link = true;
            }
            Tag::Link { dest_url, .. } => {
                self.depth.link += 1;
                let start = self.inline.as_ref().map_or(0, |text| text.text.len());
                self.link = Some((start, dest_url.to_string()));
            }
            _ => {}
        }
    }

    fn end(&mut self, tag: TagEnd) {
        match tag {
            TagEnd::Paragraph => self.flush(),
            TagEnd::Heading(_) => {
                let text = self.inline.take().unwrap_or_default();
                let level = self.heading.take().unwrap_or(1);
                self.push(Block::Heading { level, text });
            }
            TagEnd::BlockQuote(_) | TagEnd::List(_) if self.too_deep > 0 => {
                self.flush();
                self.too_deep -= 1;
            }
            TagEnd::Item if self.too_deep > 0 => self.flush(),
            TagEnd::BlockQuote(_) => {
                self.flush();
                if let Some(Frame::Quote(blocks)) = self.frames.pop() {
                    self.push(Block::Quote(blocks));
                }
            }
            TagEnd::List(_) => {
                if let Some(Frame::List { items, .. }) = self.frames.pop() {
                    self.push(Block::List(items));
                }
            }
            TagEnd::Item => {
                self.flush();
                if let Some(Frame::Item { marker, blocks }) = self.frames.pop()
                    && let Some(Frame::List { items, .. }) = self.frames.last_mut()
                {
                    items.push(Item { marker, blocks });
                }
            }
            TagEnd::CodeBlock => {
                if let Some((language, text)) = self.code.take() {
                    let text = text.trim_end_matches('\n').to_string();
                    self.push(Block::Code { language, text });
                }
            }
            TagEnd::TableCell => {
                let cell = self.inline.take().unwrap_or_default();
                if let Some(table) = &mut self.table {
                    table.row.push(cell);
                }
            }
            TagEnd::TableHead => {
                if let Some(table) = &mut self.table {
                    table.head = take(&mut table.row);
                }
            }
            TagEnd::TableRow => {
                if let Some(table) = &mut self.table {
                    let row = take(&mut table.row);
                    table.rows.push(row);
                }
            }
            TagEnd::Table => {
                if let Some(table) = self.table.take() {
                    self.push(Block::Table {
                        head: table.head,
                        rows: table.rows,
                    });
                }
            }
            TagEnd::Strong => self.depth.bold = self.depth.bold.saturating_sub(1),
            TagEnd::Emphasis => self.depth.italic = self.depth.italic.saturating_sub(1),
            TagEnd::Strikethrough => self.depth.strike = self.depth.strike.saturating_sub(1),
            TagEnd::Link if self.dropped_link => self.dropped_link = false,
            TagEnd::Link => {
                self.depth.link = self.depth.link.saturating_sub(1);
                if let Some((start, url)) = self.link.take()
                    && let Some(text) = &mut self.inline
                    && start < text.text.len()
                {
                    let shown = text.text[start..].to_owned();
                    text.links.push(Link {
                        range: start..text.text.len(),
                        url:   url.clone(),
                    });
                    self.copy_room();
                    self.host_after(&url, &shown);
                }
            }
            _ => {}
        }
    }

    fn text(&mut self, text: &str, code: bool) {
        if self.depth.link > 0 {
            self.push_text(text, code, false);
            return;
        }
        let mut finder = LinkFinder::new();
        finder.kinds(&[LinkKind::Url]);
        for piece in finder.spans(text) {
            let url = piece.kind().is_some() && is_safe_link(piece.as_str());
            let start = self.inline.as_ref().map_or(0, |styled| styled.text.len());
            self.push_text(piece.as_str(), code, url);
            if url && let Some(styled) = &mut self.inline {
                styled.links.push(Link {
                    range: start..styled.text.len(),
                    url:   piece.as_str().to_string(),
                });
                self.copy_room();
            }
        }
    }

    fn math(&mut self, source: &str, display: bool) {
        let marks = if display { "$$" } else { "$" };
        if !formula_parses(source) {
            self.text(&format!("{marks}{source}{marks}"), true);
            return;
        }
        if display && self.heading.is_none() && self.table.is_none() {
            self.flush();
            self.push(Block::Math(source.trim().to_string()));
            return;
        }
        let source: String = source.split_whitespace().collect::<Vec<_>>().join(" ");
        let style = Style {
            face: Face::new(self.depth.bold > 0, self.depth.italic > 0),
            kind: Kind::Math,
            ..Style::default()
        };
        let styled = self.inline.get_or_insert_with(Styled::default);
        let start = styled.text.len();
        styled.text.push_str(&format!("${source}$"));
        styled.spans.push(Span {
            range: start..styled.text.len(),
            style,
        });
    }

    fn host_after(&mut self, url: &str, shown: &str) {
        let Some(own) = &self.hosts_but else {
            return;
        };
        let Some(host) = outside_host(url, shown, own) else {
            return;
        };
        let Some(styled) = &mut self.inline else {
            return;
        };
        styled.text.push(' ');
        let start = styled.text.len();
        styled.text.push_str(&host);
        styled.spans.push(Span {
            range: start..styled.text.len(),
            style: Style {
                kind: Kind::Host,
                ..Style::default()
            },
        });
    }

    fn copy_room(&mut self) {
        if self.copy_rooms {
            self.push_text(COPY_ROOM.encode_utf8(&mut [0; 4]), false, false);
        }
    }

    fn push_text(&mut self, text: &str, code: bool, url: bool) {
        let style = Style {
            face:   Face::new(self.depth.bold > 0, self.depth.italic > 0),
            kind:   if code { Kind::Code } else { Kind::Text },
            strike: self.depth.strike > 0,
            link:   url || self.depth.link > 0,
        };
        let styled = self.inline.get_or_insert_with(Styled::default);
        let start = styled.text.len();
        styled.text.push_str(text);
        let end = styled.text.len();
        if style == Style::default() {
            return;
        }
        match styled.spans.last_mut() {
            Some(last) if last.range.end == start && last.style == style => last.range.end = end,
            _ => styled.spans.push(Span {
                range: start..end,
                style,
            }),
        }
    }

    fn flush(&mut self) {
        if let Some(text) = self.inline.take()
            && !text.text.trim().is_empty()
        {
            self.push(Block::Paragraph(text));
        }
    }

    fn push(&mut self, block: Block) {
        match self.frames.last_mut() {
            Some(Frame::Quote(blocks) | Frame::Item { blocks, .. }) => blocks.push(block),
            Some(Frame::List { .. }) => {}
            None => self.root.push(block),
        }
    }

    fn finish(mut self) -> Vec<Block> {
        self.flush();
        self.root
    }
}

fn formula_parses(source: &str) -> bool {
    crate::math::parse::parse(source).is_ok()
}
