use unicode_width::UnicodeWidthChar;

pub(super) fn columns(line: &str) -> usize {
    line.chars().fold(0, |column, ch| {
        if ch == '\t' { (column / 4 + 1) * 4 } else { column + ch.width().unwrap_or(0) }
    })
}

pub(super) fn message_lines(message: &str, room: usize) -> Vec<&str> {
    let room = room.max(1);
    let mut lines = Vec::new();
    for paragraph in message.split('\n') {
        let mut rest = paragraph.trim_end();
        if rest.is_empty() {
            lines.push(rest);
        }
        while !rest.is_empty() {
            let (line, next) = split_at_room(rest, room);
            lines.push(line.trim_end());
            rest = next.trim_start();
        }
    }
    lines
}

fn split_at_room(text: &str, room: usize) -> (&str, &str) {
    let mut width = 0;
    let mut space = None;
    for (at, ch) in text.char_indices() {
        let next = width + ch.width().unwrap_or(0);
        if next > room {
            let cut = match space {
                Some(space) if space > 0 => space,
                _ if at == 0 => ch.len_utf8(),
                _ => at,
            };
            return text.split_at(cut);
        }
        if ch == ' ' {
            space = Some(at);
        }
        width = next;
    }
    (text, "")
}
