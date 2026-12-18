#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct CommentRules {
    pub line:  Vec<String>,
    pub block: Option<(String, String)>,
}

impl CommentRules {
    pub fn none() -> Self {
        Self::default()
    }

    pub fn for_file(file_name: &str) -> Self {
        let name = file_name.rsplit(['/', '\\']).next().unwrap_or(file_name);
        let extension = name.rsplit_once('.').map(|(_, extension)| extension);
        match (name, extension) {
            (_, Some("rs")) => Self::rust(),
            ("Cargo.lock" | "Pipfile" | "uv.lock", _) | (_, Some("toml")) => Self::toml(),
            (_, Some("md" | "mdx" | "mdwn" | "mdc" | "markdown" | "MD")) => Self::markdown(),
            _ => Self::none(),
        }
    }

    pub fn rust() -> Self {
        Self::lines(&["// ", "/// ", "//! "])
    }

    pub fn toml() -> Self {
        Self::lines(&["# "])
    }

    pub fn markdown() -> Self {
        Self {
            line:  Vec::new(),
            block: Some(("<!--".to_string(), "-->".to_string())),
        }
    }

    fn lines(prefixes: &[&str]) -> Self {
        Self {
            line:  prefixes.iter().map(ToString::to_string).collect(),
            block: None,
        }
    }

    pub(super) fn line_prefix_len(&self, code: &str) -> usize {
        self.line
            .iter()
            .filter_map(|prefix| {
                let bare = prefix.trim_end_matches(' ');
                let rest = code.strip_prefix(bare)?;
                let spaces = rest
                    .bytes()
                    .zip(prefix[bare.len()..].bytes())
                    .take_while(|(have, want)| have == want)
                    .count();
                Some(bare.len() + spaces)
            })
            .max()
            .unwrap_or(0)
    }
}
