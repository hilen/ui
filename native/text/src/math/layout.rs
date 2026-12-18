use std::{iter::repeat_n, sync::OnceLock};

use anyhow::{Result, anyhow};
use rustybuzz::ttf_parser::{
    Face, GlyphId,
    math::{Constants, GlyphConstruction, GlyphPart, MathValue, Table},
};

use super::parse::{Class, GridKind, Level, Node};
use super::MATH_FONT_DATA;

mod structures;

#[derive(Debug, Clone, PartialEq)]
pub(crate) enum Item {
    Glyph {
        id:   u16,
        ch:   Option<char>,
        x:    f32,
        y:    f32,
        size: f32,
    },
    Rule {
        x:      f32,
        y:      f32,
        width:  f32,
        height: f32,
    },
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(crate) struct MathBox {
    pub width:  f32,
    pub ascent: f32,
    pub depth:  f32,
    pub items:  Vec<Item>,
    italic:     f32,
    accent_x:   Option<f32>,
    is_glyph:   bool,
}

impl MathBox {
    fn space(width: f32) -> Self {
        Self {
            width,
            ..Self::default()
        }
    }

    fn add(&mut self, other: MathBox, x: f32, y: f32) {
        self.ascent = self.ascent.max(other.ascent + y);
        self.depth = self.depth.max(other.depth - y);
        self.items.extend(other.items.into_iter().map(|item| match item {
            Item::Glyph {
                id,
                ch,
                x: gx,
                y: gy,
                size,
            } => Item::Glyph {
                id,
                ch,
                x: gx + x,
                y: gy + y,
                size,
            },
            Item::Rule {
                x: rx,
                y: ry,
                width,
                height,
            } => Item::Rule {
                x: rx + x,
                y: ry + y,
                width,
                height,
            },
        }));
    }

    fn rule(&mut self, x: f32, y: f32, width: f32, height: f32) {
        self.items.push(Item::Rule { x, y, width, height });
        self.ascent = self.ascent.max(y + height);
        self.depth = self.depth.max(-y);
    }

    fn raised(mut self, dy: f32) -> MathBox {
        for item in &mut self.items {
            match item {
                Item::Glyph { y, .. } | Item::Rule { y, .. } => *y += dy,
            }
        }
        self.ascent += dy;
        self.depth -= dy;
        self
    }
}

struct MathFont {
    face:  Face<'static>,
    table: Table<'static>,
    upem:  f32,
}

fn math_font() -> Result<&'static MathFont> {
    static FONT: OnceLock<Option<MathFont>> = OnceLock::new();
    FONT.get_or_init(|| {
        let face = Face::parse(MATH_FONT_DATA, 0).ok()?;
        let table = face.tables().math?;
        table.constants?;
        Some(MathFont {
            upem: f32::from(face.units_per_em()),
            face,
            table,
        })
    })
    .as_ref()
    .ok_or_else(|| anyhow!("the math font has no MATH table"))
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct Style {
    level:   Level,
    cramped: bool,
}

impl Style {
    fn sup(self) -> Self {
        Self {
            level:   match self.level {
                Level::Display | Level::Text => Level::Script,
                Level::Script | Level::ScriptScript => Level::ScriptScript,
            },
            cramped: self.cramped,
        }
    }

    fn sub(self) -> Self {
        Self {
            cramped: true,
            ..self.sup()
        }
    }

    fn num(self) -> Self {
        Self {
            level:   match self.level {
                Level::Display => Level::Text,
                Level::Text => Level::Script,
                Level::Script | Level::ScriptScript => Level::ScriptScript,
            },
            cramped: self.cramped,
        }
    }

    fn den(self) -> Self {
        Self {
            cramped: true,
            ..self.num()
        }
    }

    fn cramped(self) -> Self {
        Self {
            cramped: true,
            ..self
        }
    }

    fn at(self, level: Level) -> Self {
        Self { level, ..self }
    }

    fn is_display(self) -> bool {
        self.level == Level::Display
    }

    fn is_script(self) -> bool {
        self.level >= Level::Script
    }
}

pub(crate) fn lay_out(nodes: &[Node], size: f32, display: bool) -> Result<MathBox> {
    let font = math_font()?;
    let layout = Layout { font, size };
    let style = Style {
        level:   if display { Level::Display } else { Level::Text },
        cramped: false,
    };
    Ok(layout.list(nodes, style))
}

enum Atom {
    Box { class: Class, body: MathBox },
    Glue(f32),
}

struct Layout {
    font: &'static MathFont,
    size: f32,
}

impl Layout {
    fn constants(&self) -> Constants<'static> {
        self.font.table.constants.expect("checked when the font was parsed")
    }

    fn em(&self, style: Style) -> f32 {
        let constants = self.constants();
        let percent = match style.level {
            Level::Display | Level::Text => 100,
            Level::Script => constants.script_percent_scale_down(),
            Level::ScriptScript => constants.script_script_percent_scale_down(),
        };
        self.size * f32::from(percent) / 100.0
    }

    fn unit(&self, style: Style) -> f32 {
        self.em(style) / self.font.upem
    }

    fn value(&self, value: MathValue, style: Style) -> f32 {
        f32::from(value.value) * self.unit(style)
    }

    fn glyph(&self, ch: char, style: Style) -> MathBox {
        if let Some(id) = self.font.face.glyph_index(ch) {
            return self.glyph_box(id, Some(ch), style);
        }
        let em = self.em(style);
        MathBox {
            width: em * 0.6,
            ascent: em * 0.7,
            depth: em * 0.2,
            items: vec![Item::Glyph {
                id:   0,
                ch:   Some(ch),
                x:    0.0,
                y:    0.0,
                size: em,
            }],
            is_glyph: true,
            ..MathBox::default()
        }
    }

    fn glyph_box(&self, id: GlyphId, ch: Option<char>, style: Style) -> MathBox {
        let face = &self.font.face;
        let unit = self.unit(style);
        let advance = f32::from(face.glyph_hor_advance(id).unwrap_or_default()) * unit;
        let (ascent, depth) = face.glyph_bounding_box(id).map_or((0.0, 0.0), |rect| {
            (f32::from(rect.y_max) * unit, -f32::from(rect.y_min) * unit)
        });
        let info = self.font.table.glyph_info;
        let italic = info
            .and_then(|info| info.italic_corrections)
            .and_then(|values| values.get(id))
            .map_or(0.0, |value| self.value(value, style));
        let accent_x = info
            .and_then(|info| info.top_accent_attachments)
            .and_then(|values| values.get(id))
            .map(|value| self.value(value, style));
        MathBox {
            width: advance,
            ascent,
            depth,
            items: vec![Item::Glyph {
                id: id.0,
                ch,
                x: 0.0,
                y: 0.0,
                size: self.em(style),
            }],
            italic,
            accent_x,
            is_glyph: true,
        }
    }

    fn construction(&self, ch: char, vertical: bool) -> Option<(GlyphId, GlyphConstruction<'static>)> {
        let id = self.font.face.glyph_index(ch)?;
        let variants = self.font.table.variants?;
        let constructions = if vertical {
            variants.vertical_constructions
        } else {
            variants.horizontal_constructions
        };
        Some((id, constructions.get(id)?))
    }

    fn stretched(&self, ch: char, target: f32, vertical: bool, style: Style) -> MathBox {
        let Some((id, construction)) = self.construction(ch, vertical) else {
            return self.glyph(ch, style);
        };
        let unit = self.unit(style);
        let mut biggest = None;
        for variant in construction.variants {
            biggest = Some(variant.variant_glyph);
            if f32::from(variant.advance_measurement) * unit >= target {
                return self.variant(variant.variant_glyph, id, ch, style);
            }
        }
        if let Some(assembly) = construction.assembly {
            return self.assembled(assembly.parts.into_iter().collect(), target, vertical, style);
        }
        match biggest {
            Some(glyph) => self.variant(glyph, id, ch, style),
            None => self.glyph(ch, style),
        }
    }

    fn variant(&self, glyph: GlyphId, base: GlyphId, ch: char, style: Style) -> MathBox {
        self.glyph_box(glyph, (glyph == base).then_some(ch), style)
    }

    fn assembled(
        &self,
        parts: Vec<GlyphPart>,
        target: f32,
        vertical: bool,
        style: Style,
    ) -> MathBox {
        let unit = self.unit(style);
        let min_overlap = self
            .font
            .table
            .variants
            .map_or(0.0, |variants| f32::from(variants.min_connector_overlap) * unit);
        let advance = |part: &GlyphPart| f32::from(part.full_advance) * unit;

        let mut chosen = Vec::new();
        for repeats in 0..100 {
            chosen = parts
                .iter()
                .flat_map(|part| {
                    let count = if part.part_flags.extender() { repeats } else { 1 };
                    repeat_n(*part, count)
                })
                .collect::<Vec<_>>();
            let joints: f32 = chosen.len().saturating_sub(1) as f32;
            let longest: f32 = chosen.iter().map(advance).sum::<f32>() - joints * min_overlap;
            if longest >= target {
                break;
            }
        }
        let joints = chosen.len().saturating_sub(1);
        let joint_count: f32 = joints as f32;
        let longest: f32 = chosen.iter().map(advance).sum::<f32>() - joint_count * min_overlap;
        let spare = if joints == 0 {
            0.0
        } else {
            (longest - target).max(0.0) / joint_count
        };

        let mut result = MathBox::default();
        let mut at = 0.0;
        for (index, part) in chosen.iter().enumerate() {
            let piece = self.glyph_box(part.glyph_id, None, style);
            if vertical {
                let bottom = self
                    .font
                    .face
                    .glyph_bounding_box(part.glyph_id)
                    .map_or(0.0, |rect| f32::from(rect.y_min) * unit);
                result.width = result.width.max(piece.width);
                result.add(piece, 0.0, at - bottom);
            } else {
                result.add(piece, at, 0.0);
            }
            if let Some(next) = chosen.get(index + 1) {
                let most = f32::from(part.end_connector_length.min(next.start_connector_length)) * unit;
                let overlap = (min_overlap + spare).min(most.max(min_overlap));
                at += advance(part) - overlap;
            } else {
                at += advance(part);
            }
        }
        if vertical {
            result.ascent = at;
            result.depth = 0.0;
        } else {
            result.width = at;
        }
        result
    }

    fn delimiter(&self, ch: char, target: f32, style: Style) -> MathBox {
        let glyph = self.stretched(ch, target, true, style);
        let axis = self.value(self.constants().axis_height(), style);
        let dy = axis - (glyph.ascent - glyph.depth) / 2.0;
        glyph.raised(dy)
    }

    fn list(&self, nodes: &[Node], style: Style) -> MathBox {
        let mut style = style;
        let mut atoms: Vec<Atom> = Vec::new();
        for node in nodes {
            match node {
                Node::Style(level) => style = style.at(*level),
                Node::Space(em) => atoms.push(Atom::Glue(em * self.em(style))),
                _ => {
                    let (class, body) = self.node(node, style);
                    atoms.push(Atom::Box { class, body });
                }
            }
        }

        let mut previous: Option<usize> = None;
        for index in 0..atoms.len() {
            let Atom::Box { class, .. } = atoms[index] else {
                continue;
            };
            let before = previous.map(|at| match &atoms[at] {
                Atom::Box { class, .. } => *class,
                Atom::Glue(_) => Class::Ord,
            });
            if class == Class::Bin
                && matches!(
                    before,
                    None | Some(Class::Bin | Class::Op | Class::Rel | Class::Open | Class::Punct)
                )
            {
                set_class(&mut atoms[index], Class::Ord);
            }
            if matches!(class, Class::Rel | Class::Close | Class::Punct)
                && let Some(at) = previous
                && matches!(
                    atoms[at],
                    Atom::Box {
                        class: Class::Bin,
                        ..
                    }
                )
            {
                set_class(&mut atoms[at], Class::Ord);
            }
            previous = Some(index);
        }
        if let Some(at) = previous
            && matches!(
                atoms[at],
                Atom::Box {
                    class: Class::Bin,
                    ..
                }
            )
        {
            set_class(&mut atoms[at], Class::Ord);
        }

        let mut result = MathBox::default();
        let mut x = 0.0;
        let mut last: Option<Class> = None;
        let count = atoms.len();
        for atom in atoms {
            match atom {
                Atom::Glue(width) => x += width,
                Atom::Box { class, body } => {
                    if let Some(left) = last {
                        x += spacing(left, class, style) * self.em(style);
                    }
                    let width = body.width;
                    let italic = body.italic;
                    let single = count == 1;
                    if single {
                        result.italic = body.italic;
                        result.accent_x = body.accent_x;
                        result.is_glyph = body.is_glyph;
                    }
                    result.add(body, x, 0.0);
                    x += width;
                    if !single {
                        x += italic;
                    }
                    last = Some(class);
                }
            }
        }
        result.width = x;
        result
    }

    fn node(&self, node: &Node, style: Style) -> (Class, MathBox) {
        match node {
            Node::Char { ch, class } => (*class, self.glyph(*ch, style)),
            Node::Text(text) => (Class::Ord, self.text(text, style)),
            Node::Group(list) => {
                let mut body = self.list(list, style);
                body.is_glyph = false;
                (Class::Ord, body)
            }
            Node::Scripts { base, sup, sub } => self.scripts(base, sup.as_deref(), sub.as_deref(), style),
            Node::Frac {
                num,
                den,
                rule,
                level,
                delims,
            } => (
                Class::Inner,
                self.fraction(num, den, *rule, *level, *delims, style),
            ),
            Node::Sqrt { index, body } => (Class::Ord, self.root(index.as_deref(), body, style)),
            Node::Op { .. } => (Class::Op, self.operator(node, style)),
            Node::Fenced { left, right, body } => (Class::Inner, self.fenced(*left, *right, body, style)),
            Node::Big { ch, size, class } => {
                let em = self.em(style);
                let target = [1.2, 1.8, 2.4, 3.0][usize::from(size.saturating_sub(1).min(3))] * em;
                (*class, self.delimiter(*ch, target, style))
            }
            Node::Accent { ch, wide, body } => (Class::Ord, self.accent(*ch, *wide, body, style)),
            Node::Overline(body) => (Class::Ord, self.overline(body, style)),
            Node::Underline(body) => (Class::Ord, self.underline(body, style)),
            Node::Brace { over, body } => (Class::Ord, self.brace(*over, body, style)),
            Node::Stack { base, over, under } => {
                let class = match base.as_slice() {
                    [Node::Char { class, .. }] => *class,
                    _ => Class::Ord,
                };
                let base = self.list(base, style);
                (class, self.limits(base, over.as_deref(), under.as_deref(), style))
            }
            Node::Grid { kind, rows } => (Class::Inner, self.grid(*kind, rows, style)),
            Node::Space(em) => (Class::Ord, MathBox::space(em * self.em(style))),
            Node::Style(_) => (Class::Ord, MathBox::default()),
        }
    }

    fn text(&self, text: &str, style: Style) -> MathBox {
        let mut result = MathBox::default();
        let mut x = 0.0;
        for ch in text.chars() {
            if ch == ' ' {
                x += self.space_width(style);
                continue;
            }
            let glyph = self.glyph(ch, style);
            let width = glyph.width;
            result.add(glyph, x, 0.0);
            x += width;
        }
        result.width = x;
        result
    }

    fn space_width(&self, style: Style) -> f32 {
        self.font
            .face
            .glyph_index(' ')
            .and_then(|id| self.font.face.glyph_hor_advance(id))
            .map_or(self.em(style) / 3.0, |advance| {
                f32::from(advance) * self.unit(style)
            })
    }
}

fn padded(body: MathBox, pad: f32) -> MathBox {
    let width = body.width + pad * 2.0;
    let mut result = MathBox::default();
    result.add(body, pad, 0.0);
    result.width = width;
    result
}

fn ink_center(layout: &Layout, accent: &MathBox) -> f32 {
    let Some(Item::Glyph { id, size, .. }) = accent.items.first() else {
        return accent.width / 2.0;
    };
    let unit = size / layout.font.upem;
    layout
        .font
        .face
        .glyph_bounding_box(GlyphId(*id))
        .map_or(accent.width / 2.0, |rect| {
            f32::midpoint(f32::from(rect.x_min), f32::from(rect.x_max)) * unit
        })
}

fn set_class(atom: &mut Atom, new: Class) {
    if let Atom::Box { class, .. } = atom {
        *class = new;
    }
}

fn spacing(left: Class, right: Class, style: Style) -> f32 {
    use Class::{Bin, Close, Inner, Op, Open, Ord, Punct, Rel};
    const THIN: f32 = 3.0 / 18.0;
    const MED: f32 = 4.0 / 18.0;
    const THICK: f32 = 5.0 / 18.0;
    let (space, always) = match (left, right) {
        (Ord | Close | Inner, Op) | (Op, Ord | Op) => (THIN, true),
        (Ord | Op | Close, Inner) | (Punct, _) | (Inner, Ord | Open | Punct | Inner) => (THIN, false),
        (Ord | Op | Close | Inner, Bin) | (Bin, Ord | Op | Open | Inner) => (MED, false),
        (Ord | Op | Close | Inner, Rel) | (Rel, Ord | Op | Open | Inner) => (THICK, false),
        _ => (0.0, true),
    };
    if always || !style.is_script() { space } else { 0.0 }
}
