use super::{CodeScope, Parsed, Token};

pub(super) const NAME: &str = "math";
const ENDING: &str = "math";
const KEYWORDS: [&str; 6] = ["impl", "let", "var", "if", "else", "self"];
const DECLARES: &str = "let";

pub(super) fn reads_file(file_name: &str) -> bool {
    let name = file_name.rsplit(['/', '\\']).next().unwrap_or(file_name);
    name.rsplit_once('.')
        .is_some_and(|(_, ending)| ending.eq_ignore_ascii_case(ENDING))
}

pub(super) fn parse(code: &str) -> Parsed {
    let mut parsed = Parsed {
        tokens: Vec::new(),
        scopes: Vec::new(),
    };
    let mut start = 0;
    for line in code.split_inclusive('\n') {
        parse_line(line, start, &mut parsed);
        start += line.len();
    }
    parsed
}

fn parse_line(line: &str, start: usize, parsed: &mut Parsed) {
    let text = line.strip_suffix('\n').unwrap_or(line);
    let bytes = text.as_bytes();
    let mut at = 0;
    let mut head = true;
    let mut declares = false;
    while let Some(&byte) = bytes.get(at) {
        if byte == b'/' && bytes.get(at + 1) == Some(&b'/') {
            parsed.tokens.push((start + at..start + line.len(), Token::Comment));
            parsed.scopes.push((start + at..start + text.len() + 1, CodeScope::Comment));
            return;
        }
        if byte.is_ascii_digit() {
            let end = number_end(bytes, at);
            parsed.tokens.push((start + at..start + end, Token::Number));
            (head, declares) = (false, false);
            at = end;
        } else if byte.is_ascii_alphabetic() || byte == b'_' {
            let end = at + count(&bytes[at..], is_name_byte);
            let word = &text[at..end];
            let rest = &bytes[end..];
            let token = if KEYWORDS.contains(&word) {
                Some(Token::Keyword)
            } else if byte.is_ascii_uppercase() {
                Some(capital(word, declares))
            } else if is_called(rest) || (head && heads_function(rest)) {
                Some(Token::Function)
            } else {
                None
            };
            if let Some(token) = token {
                parsed.tokens.push((start + at..start + end, token));
            }
            (head, declares) = (false, word == DECLARES);
            at = end;
        } else {
            if !byte.is_ascii_whitespace() {
                (head, declares) = (false, false);
            }
            at += 1;
        }
    }
}

fn is_name_byte(byte: u8) -> bool {
    byte.is_ascii_alphanumeric() || byte == b'_'
}

fn capital(word: &str, declared: bool) -> Token {
    let capitals = word
        .bytes()
        .all(|byte| byte.is_ascii_uppercase() || byte.is_ascii_digit() || byte == b'_');
    if capitals && (declared || word.len() > 1) {
        Token::Constant
    } else {
        Token::Type
    }
}

fn count(bytes: &[u8], test: impl Fn(u8) -> bool) -> usize {
    bytes.iter().take_while(|byte| test(**byte)).count()
}

fn after_room(rest: &[u8]) -> &[u8] {
    &rest[count(rest, |byte| byte == b' ' || byte == b'\t')..]
}

fn is_called(rest: &[u8]) -> bool {
    after_room(rest).first() == Some(&b'(')
}

fn heads_function(rest: &[u8]) -> bool {
    let rest = after_room(rest);
    rest.first() == Some(&b'{') || rest.starts_with(b"->")
}

fn number_end(bytes: &[u8], start: usize) -> usize {
    let digits = |at: usize| at + count(&bytes[at..], |byte| byte.is_ascii_digit());
    let digit_at = |at: usize| bytes.get(at).is_some_and(u8::is_ascii_digit);
    let mut end = digits(start);
    if bytes.get(end) == Some(&b'.') && digit_at(end + 1) {
        end = digits(end + 1);
    }
    if matches!(bytes.get(end), Some(b'e' | b'E')) {
        let sign = usize::from(matches!(bytes.get(end + 1), Some(b'+' | b'-')));
        if digit_at(end + 1 + sign) {
            end = digits(end + 1 + sign);
        }
    }
    if bytes.get(end) == Some(&b'i') && !bytes.get(end + 1).copied().is_some_and(is_name_byte) {
        end += 1;
    }
    end
}
