mod comments;
mod edit;
mod find;
mod line_edit;
mod marks;
mod pairs;
mod snippet;
mod text;

use std::{ffi::{CStr, CString, c_char}, ops::Range};
use crate::syntax::CodeScope;
use comments::CommentRules;
use pairs::{BracketRules, Typed};
use text::{CodePos, CodeText};
use find::{FindOptions, FindState};
use edit::LinesChanged;

#[derive(Default)]
struct Editor {
    text: CodeText,
    find: FindState,
    lookup: FindState,
    pairs: BracketRules,
    comments: CommentRules,
    scopes: Vec<(Range<usize>, CodeScope)>,
    killed: String,
    copied: String,
    line_clip: bool,
    output: CString,
    edits: Vec<(CodePos, CodePos, String)>,
}

#[unsafe(no_mangle)]
extern "C" fn hl_editor_new() -> *mut Editor {
    Box::into_raw(Box::new(Editor::default()))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_editor_drop(handle: *mut Editor) {
    drop(unsafe { Box::from_raw(handle) });
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_editor_text(handle: *mut Editor, line: i64) -> *const c_char {
    let editor = unsafe { &mut *handle };
    let value = match line {
        -1 => editor.text.text(),
        -2 => editor.text.selected_text(),
        -3 => editor.copied.clone(),
        -4 => editor.find.status(),
        -5 => editor.lookup.error().map(ToString::to_string).unwrap_or_default(),
        _ => editor.text.lines().get(line as usize).cloned().unwrap_or_default(),
    };
    editor.output = CString::new(value).unwrap_or_default();
    editor.output.as_ptr()
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_editor_info(handle: *const Editor, key: i32, line: i64) -> i64 {
    let editor = unsafe { &*handle };
    let text = &editor.text;
    let cursor = text.cursor();
    let index = line as usize;
    match key {
        0 => text.line_count() as i64,
        1 => cursor.line as i64,
        2 => cursor.byte as i64,
        3 => text.version as i64,
        4 => i64::from(text.can_undo()),
        5 => i64::from(text.can_redo()),
        6 => i64::from(text.snippet_active()),
        7 => text.tab_width() as i64,
        8 => text.selection().map_or(-1, |(p, _)| p.line as i64),
        9 => text.selection().map_or(-1, |(p, _)| p.byte as i64),
        10 => text.selection().map_or(-1, |(_, p)| p.line as i64),
        11 => text.selection().map_or(-1, |(_, p)| p.byte as i64),
        20 | 24 => if key == 20 { editor.find.matches() } else { editor.lookup.matches() }.len() as i64,
        21..=23 | 25..=27 => {
            let state = if key < 24 { &editor.find } else { &editor.lookup };
            state.matches().get(index).map_or(-1, |(a, b)| match key % 4 {
                1 => a.line as i64, 2 => a.byte as i64, _ => b.byte as i64,
            })
        }
        28 => editor.find.current().map_or(-1, |n| n as i64),
        29 => editor.find.on_line(index).len() as i64,
        15 => text.lines().iter().map(|line| marks::columns(line)).max().unwrap_or(0) as i64,
        16 => marks::columns(text.line(index)) as i64,
        17 => {
            let line = text.line(index);
            marks::columns(&line[..line.len() - line.trim_start().len()]) as i64
        }
        12..=14 if index < text.line_count() => text.selected_on(index).map_or(-1, |(span, more)| match key {
            12 => span.start as i64,
            13 => span.end as i64,
            _ => i64::from(more),
        }),
        _ => -1,
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_editor_scope(handle: *mut Editor, start: i64, end: i64, comment: bool) {
    let editor = unsafe { &mut *handle };
    if start < 0 {
        editor.scopes.clear();
    } else {
        editor.scopes.push((start as usize..end as usize, if comment { CodeScope::Comment } else { CodeScope::String }));
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_editor_action(
    handle: *mut Editor, action: *const c_char, value: *const c_char,
    start_line: i64, start_byte: i64, end_line: i64, end_byte: i64, arg: i64,
) {
    let editor = unsafe { &mut *handle };
    let action = unsafe { CStr::from_ptr(action) }.to_string_lossy();
    let value = unsafe { CStr::from_ptr(value) }.to_string_lossy();
    let text = &mut editor.text;
    let from = text.clamp(CodePos::new(start_line.max(0) as usize, start_byte.max(0) as usize));
    let to = text.clamp(CodePos::new(end_line.max(0) as usize, end_byte.max(0) as usize));
    let extend = arg != 0;
    let old = text.version;
    let count = text.line_count();
    match action.as_ref() {
        "search" | "lookup" => {
            let find = if action == "search" { &mut editor.find } else { &mut editor.lookup };
            find.open = true;
            find.query = value.into_owned();
            find.options = FindOptions { case_sensitive: arg & 1 != 0, whole_word: arg & 2 != 0, regex: arg & 4 != 0 };
            find.search(text.lines());
            find.settle(text.cursor());
        }
        "close search" => {
            editor.find.open = false;
            editor.find.close();
        }
        "step" => { editor.find.step(arg > 0); }
        "replace match" => {
            if let Some((a, b, replacement)) = editor.find.current_replacement(text.lines(), &value) {
                text.replace_range(a, b, &replacement);
            }
        }
        "replace matches" => {
            let edits = editor.find.replacements(text.lines(), &value);
            text.replace_all(&edits);
        }
        "set" => { text.set_text(&value); editor.edits.clear(); }
        "no pairs" => editor.pairs = BracketRules::none(),
        "comments" => editor.comments = CommentRules::for_file(&value),
        "file" => {
            editor.pairs = BracketRules::for_file(&value);
            editor.comments = CommentRules::for_file(&value);
        }
        "tab width" => text.set_tab_width(arg.max(1) as usize),
        "move" => text.move_to(from, extend),
        "select" => text.select(from, to),
        "word" => text.select_word(from),
        "line" => text.select_line(from.line),
        "all" => text.select_all(),
        "lines" => text.select_lines(),
        "left" => text.move_left(extend),
        "right" => text.move_right(extend),
        "vertical" => text.move_lines(arg as isize, start_line != 0),
        "home" => text.move_home(extend),
        "end" => text.move_end(extend),
        "first" => text.move_to_start(extend),
        "last" => text.move_to_end(extend),
        "word left" => text.move_word_left(extend),
        "word right" => text.move_word_right(extend),
        "type" => {
            for ch in value.chars().filter(|ch| !ch.is_control()) {
                if let Typed::Changed(change) = text.type_paired(ch, &editor.pairs, &editor.scopes) {
                    text.drop_far_regions();
                    if change.inserted > 1 { editor.scopes.clear() }
                }
            }
        }
        "enter" => { text.new_line_paired(&editor.pairs, &editor.scopes); }
        "above" => { text.new_line_above(); }
        "below" => { text.new_line_below(); }
        "backspace" => { text.delete_pair().or_else(|| text.delete_backward()); }
        "delete" => { text.delete_forward(); }
        "delete left" => { text.delete_word_backward(); }
        "delete right" => { text.delete_word_forward(); }
        "delete start" => { text.delete_to_line_start(); }
        "delete end" => { text.delete_to_line_end(); }
        "delete lines" => { text.delete_lines(); }
        "duplicate" => { text.duplicate_lines(extend); }
        "move block" => { text.move_block(extend); }
        "transpose" => { text.transpose(); }
        "join" => { text.join_lines(&editor.comments); }
        "comment" => { text.toggle_comment(&editor.comments); }
        "kill" => {
            if let Some((line, _)) = text.kill_to_line_end() { editor.killed = line; }
        }
        "yank" if !editor.killed.is_empty() => { text.insert(&editor.killed); }
        "tab" => { if !text.next_stop() { text.indent(); } }
        "outdent" => { if !text.previous_stop() { text.outdent(); } }
        "stop" => { text.end_snippet(); text.move_to(text.cursor(), false); }
        "undo" => { text.undo(); }
        "redo" => { text.redo(); }
        "replace" => { text.replace_range(from, to, &value); }
        "keep" => { text.replace_kept(from, to, &value); }
        "joined" => { text.replace_joined(arg as u64, from, to, &value); }
        "queue" => editor.edits.push((from, to, value.into_owned())),
        "apply" => { text.replace_all(&editor.edits); editor.edits.clear(); }
        "snippet" => { text.insert_snippet(from, to, &value); }
        "joined snippet" => { text.insert_snippet_joined(arg as u64, from, to, &value); }
        "cut" | "copy" => {
            editor.line_clip = text.selection().is_none();
            editor.copied = if editor.line_clip {
                if action == "cut" { text.cut_line().0 } else { text.line_with_break() }
            } else {
                let copied = text.selected_text();
                if action == "cut" { text.delete_selection(); }
                copied
            };
        }
        "paste" => {
            if editor.line_clip && editor.copied == value && text.selection().is_none() {
                text.paste_line(&value);
            } else {
                text.insert(&value);
            }
        }
        _ => {}
    }
    if editor.find.open && old != text.version {
        editor.find.lines_changed(text.lines(), LinesChanged { start: 0, removed: count, inserted: text.line_count() });
        editor.find.settle(text.cursor());
    }
    text.drop_far_snippet();
    text.take_mirrored();
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_editor_wrap(handle: *mut Editor, message: *const c_char, room: i64) -> *const c_char {
    let editor = unsafe { &mut *handle };
    let value = unsafe { CStr::from_ptr(message) }.to_string_lossy();
    let wrapped = marks::message_lines(&value, room.max(1) as usize).join("\n");
    editor.output = CString::new(wrapped).unwrap_or_default();
    editor.output.as_ptr()
}
