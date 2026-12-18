use std::{borrow::Cow, error::Error, ops::Range, str::FromStr, sync::OnceLock};

use syntect::{
    parsing::{ParseState, Scope, ScopeStack, ScopeStackOp, SyntaxReference, SyntaxSet},
    util::LinesWithEndings,
};

use std::ffi::{CStr, c_char};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum CodeScope { Comment, String }

mod math;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
enum Token {
    Comment,
    String,
    Number,
    Constant,
    Keyword,
    Function,
    Type,
    Inserted,
    Deleted,
}

struct Parsed {
    tokens: Vec<(Range<usize>, Token)>,
    scopes: Vec<(Range<usize>, CodeScope)>,
}

const RULES: [(&str, Token); 17] = [
    ("comment", Token::Comment),
    ("string", Token::String),
    ("constant.numeric", Token::Number),
    ("constant", Token::Constant),
    ("markup.inserted", Token::Inserted),
    ("markup.deleted", Token::Deleted),
    ("entity.name.function", Token::Function),
    ("support.function", Token::Function),
    ("variable.function", Token::Function),
    ("support.macro", Token::Function),
    ("entity.name", Token::Type),
    ("support.type", Token::Type),
    ("support.class", Token::Type),
    ("keyword", Token::Keyword),
    ("storage", Token::Keyword),
    ("variable.language", Token::Keyword),
    ("entity.other.attribute-name", Token::Constant),
];

fn syntaxes() -> &'static SyntaxSet {
    static SYNTAXES: OnceLock<SyntaxSet> = OnceLock::new();
    SYNTAXES.get_or_init(two_face::syntax::extra_newlines)
}

fn scope_rules() -> &'static [(Scope, CodeScope)] {
    static SCOPES_PARSED: OnceLock<Vec<(Scope, CodeScope)>> = OnceLock::new();
    SCOPES_PARSED.get_or_init(|| {
        [("comment", CodeScope::Comment), ("string", CodeScope::String)]
            .iter()
            .filter_map(|(prefix, scope)| Some((Scope::from_str(prefix).ok()?, *scope)))
            .collect()
    })
}

fn line_comment() -> Option<Scope> {
    static LINE_COMMENT: OnceLock<Option<Scope>> = OnceLock::new();
    *LINE_COMMENT.get_or_init(|| Scope::from_str("comment.line").ok())
}

fn pops_line_comment(stack: &ScopeStack, op: &ScopeStackOp) -> bool {
    let (ScopeStackOp::Pop(count), Some(line_comment)) = (op, line_comment()) else {
        return false;
    };
    stack
        .as_slice()
        .iter()
        .rev()
        .take(*count)
        .any(|scope| line_comment.is_prefix_of(*scope))
}

fn rules() -> &'static [(Scope, Token)] {
    static RULES_PARSED: OnceLock<Vec<(Scope, Token)>> = OnceLock::new();
    RULES_PARSED.get_or_init(|| {
        RULES
            .iter()
            .filter_map(|(prefix, token)| Some((Scope::from_str(prefix).ok()?, *token)))
            .collect()
    })
}

fn syntax_for_file(file_name: &str) -> Option<&'static SyntaxReference> {
    let name = file_name.rsplit(['/', '\\']).next()?;
    let syntaxes = syntaxes();
    syntaxes.find_syntax_by_extension(name).or_else(|| {
        let (_, extension) = name.rsplit_once('.')?;
        syntaxes.find_syntax_by_extension(extension)
    })
}

struct Syntect {
    syntax: &'static SyntaxReference,
    state:  ParseState,
    stack:  ScopeStack,
}

impl Syntect {
    fn new(syntax: &'static SyntaxReference) -> Self {
        Self {
            syntax,
            state: ParseState::new(syntax),
            stack: ScopeStack::new(),
        }
    }

    fn reset(&mut self) {
        self.state = ParseState::new(self.syntax);
        self.stack = ScopeStack::new();
    }

    fn parse(&mut self, code: &str) -> Parsed {
        let syntaxes = syntaxes();
        let mut tokens: Vec<(Range<usize>, Token)> = Vec::new();
        let mut scopes: Vec<(Range<usize>, CodeScope)> = Vec::new();
        let mut line_start = 0;
        for line in LinesWithEndings::from(code) {
            let ended = if line.ends_with('\n') {
                Cow::Borrowed(line)
            } else {
                Cow::Owned(format!("{line}\n"))
            };
            let ops = match self.state.parse_line(&ended, syntaxes) {
                Ok(ops) => ops,
                Err(err) => {
                    self.failed(line_start, &err);
                    break;
                }
            };
            let mut at = 0;
            let mut scope_at = 0;
            let break_at = ended.len() - 1;
            let mut comment_ended = false;
            for (offset, op) in ops {
                push_scope(
                    &mut scopes,
                    line_start + scope_at..line_start + offset,
                    &self.stack,
                );
                scope_at = offset;
                comment_ended |= offset == break_at && pops_line_comment(&self.stack, &op);
                let offset = offset.min(line.len());
                push(&mut tokens, line_start + at..line_start + offset, &self.stack);
                at = offset;
                if let Err(err) = self.stack.apply(&op) {
                    self.failed(line_start, &err);
                    return Parsed { tokens, scopes };
                }
            }
            push(&mut tokens, line_start + at..line_start + line.len(), &self.stack);
            push_scope(
                &mut scopes,
                line_start + scope_at..line_start + ended.len(),
                &self.stack,
            );
            if comment_ended
                && let Some((range, CodeScope::Comment)) = scopes.last_mut()
                && range.end == line_start + break_at
            {
                range.end = line_start + ended.len();
            }
            line_start += line.len();
        }
        Parsed { tokens, scopes }
    }

    fn failed(&mut self, at: usize, err: &dyn Error) {
        eprintln!("{} code not colored past byte {at}: {err}", self.syntax.name);
        self.reset();
    }
}

fn push_scope(scopes: &mut Vec<(Range<usize>, CodeScope)>, range: Range<usize>, stack: &ScopeStack) {
    if range.is_empty() {
        return;
    }
    let Some(scope) = stack.as_slice().iter().rev().find_map(|scope| {
        scope_rules()
            .iter()
            .find(|(prefix, _)| prefix.is_prefix_of(*scope))
            .map(|(_, kind)| *kind)
    }) else {
        return;
    };
    match scopes.last_mut() {
        Some((last, kind)) if last.end == range.start && *kind == scope => last.end = range.end,
        _ => scopes.push((range, scope)),
    }
}

fn push(tokens: &mut Vec<(Range<usize>, Token)>, range: Range<usize>, stack: &ScopeStack) {
    if range.is_empty() {
        return;
    }
    let Some(token) = stack.as_slice().iter().rev().find_map(|scope| {
        rules()
            .iter()
            .find(|(prefix, _)| prefix.is_prefix_of(*scope))
            .map(|(_, token)| *token)
    }) else {
        return;
    };
    match tokens.last_mut() {
        Some((last, kind)) if last.end == range.start && *kind == token => last.end = range.end,
        _ => tokens.push((range, token)),
    }
}

struct Syntax {
    parser: Option<Syntect>,
    parsed: Parsed,
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_syntax_new(name: *const c_char, file: bool) -> *mut Syntax {
    let name = unsafe { CStr::from_ptr(name) }.to_string_lossy();
    let math = if file { math::reads_file(&name) } else { name.eq_ignore_ascii_case(math::NAME) };
    let parser = if math {
        None
    } else {
        let found = if file { syntax_for_file(&name) } else { syntaxes().find_syntax_by_token(&name) };
        let Some(syntax) = found else { return std::ptr::null_mut() };
        Some(Syntect::new(syntax))
    };
    Box::into_raw(Box::new(Syntax { parser, parsed: Parsed { tokens: Vec::new(), scopes: Vec::new() } }))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_syntax_parse(handle: *mut Syntax, code: *const c_char) -> i64 {
    let syntax = unsafe { &mut *handle };
    let code = unsafe { CStr::from_ptr(code) }.to_string_lossy();
    syntax.parsed = match &mut syntax.parser {
        Some(parser) => parser.parse(&code),
        None => math::parse(&code),
    };
    syntax.parsed.tokens.len() as i64
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_syntax_part(handle: *const Syntax, index: i64, field: i32) -> i64 {
    let parsed = unsafe { &(*handle).parsed };
    let index = index as usize;
    if field == 3 {
        return parsed.scopes.len() as i64;
    }
    let (range, kind) = if field >= 4 {
        let Some((range, kind)) = parsed.scopes.get(index) else { return -1 };
        (range, *kind as i64)
    } else {
        let Some((range, kind)) = parsed.tokens.get(index) else { return -1 };
        (range, *kind as i64)
    };
    match field {
        0 | 4 => range.start as i64,
        1 | 5 => range.end as i64,
        _ => kind,
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_syntax_drop(handle: *mut Syntax) {
    drop(unsafe { Box::from_raw(handle) });
}
