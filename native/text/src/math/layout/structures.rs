use super::*;

impl Layout {
    pub(super) fn scripts(
        &self,
        base: &Node,
        sup: Option<&[Node]>,
        sub: Option<&[Node]>,
        style: Style,
    ) -> (Class, MathBox) {
        match base {
            Node::Op {
                limits,
                display_limits,
                ..
            } if limits.unwrap_or(*display_limits && style.is_display()) => {
                let op = self.operator(base, style);
                return (Class::Op, self.limits(op, sup, sub, style));
            }
            Node::Brace { over, body } => {
                let brace = self.brace(*over, body, style);
                let (sup, sub) = if *over { (sup, None) } else { (None, sub) };
                return (Class::Ord, self.limits(brace, sup, sub, style));
            }
            _ => {}
        }
        let (class, base_box) = self.node(base, style);
        let is_op = matches!(base, Node::Op { .. });
        (class, self.attach_scripts(base_box, is_op, sup, sub, style))
    }

    pub(super) fn attach_scripts(
        &self,
        base: MathBox,
        is_op: bool,
        sup: Option<&[Node]>,
        sub: Option<&[Node]>,
        style: Style,
    ) -> MathBox {
        let c = self.constants();
        let raised = style.sup();
        let lowered = style.sub();
        let sup = sup.map(|nodes| self.list(nodes, raised));
        let sub = sub.map(|nodes| self.list(nodes, lowered));

        let plain = base.is_glyph && !is_op;
        let mut up = sup.as_ref().map_or(0.0, |sup| {
            let shift = if style.cramped {
                self.value(c.superscript_shift_up_cramped(), style)
            } else {
                self.value(c.superscript_shift_up(), style)
            };
            let drop = if plain {
                0.0
            } else {
                base.ascent - self.value(c.superscript_baseline_drop_max(), raised)
            };
            let bottom = sup.depth + self.value(c.superscript_bottom_min(), style);
            shift.max(drop).max(bottom)
        });
        let mut down = sub.as_ref().map_or(0.0, |sub| {
            let shift = self.value(c.subscript_shift_down(), style);
            let drop = if plain {
                0.0
            } else {
                base.depth + self.value(c.subscript_baseline_drop_min(), lowered)
            };
            let top = sub.ascent - self.value(c.subscript_top_max(), style);
            shift.max(drop).max(top)
        });
        if let (Some(sup_box), Some(sub_box)) = (&sup, &sub) {
            let gap = (up - sup_box.depth) - (sub_box.ascent - down);
            let min_gap = self.value(c.sub_superscript_gap_min(), style);
            if gap < min_gap {
                down += min_gap - gap;
                let most =
                    self.value(c.superscript_bottom_max_with_subscript(), style) - (up - sup_box.depth);
                if most > 0.0 {
                    let lift = most.min(min_gap - gap);
                    up += lift;
                    down -= lift;
                }
            }
        }

        let after = self.value(c.space_after_script(), style);
        let width = base.width;
        let italic = base.italic;
        let mut result = MathBox::default();
        result.add(base, 0.0, 0.0);
        let mut right = width;
        if let Some(sup) = sup {
            let x = if is_op { width } else { width + italic };
            right = right.max(x + sup.width);
            result.add(sup, x, up);
        }
        if let Some(sub) = sub {
            let x = if is_op { width - italic } else { width };
            right = right.max(x + sub.width);
            result.add(sub, x, -down);
        }
        result.width = right + after;
        result
    }

    pub(super) fn limits(&self, base: MathBox, over: Option<&[Node]>, under: Option<&[Node]>, style: Style) -> MathBox {
        let c = self.constants();
        let over = over.map(|nodes| self.list(nodes, style.sup()));
        let under = under.map(|nodes| self.list(nodes, style.sub()));
        let width = base
            .width
            .max(over.as_ref().map_or(0.0, |over| over.width))
            .max(under.as_ref().map_or(0.0, |under| under.width));
        let italic = base.italic;
        let (ascent, depth) = (base.ascent, base.depth);
        let mut result = MathBox::default();
        let base_width = base.width;
        result.add(base, (width - base_width) / 2.0, 0.0);
        if let Some(over) = over {
            let gap = (self.value(c.upper_limit_gap_min(), style) + over.depth)
                .max(self.value(c.upper_limit_baseline_rise_min(), style));
            let x = (width - over.width) / 2.0 + italic / 2.0;
            result.add(over, x, ascent + gap);
        }
        if let Some(under) = under {
            let gap = (self.value(c.lower_limit_gap_min(), style) + under.ascent)
                .max(self.value(c.lower_limit_baseline_drop_min(), style));
            let x = (width - under.width) / 2.0 - italic / 2.0;
            result.add(under, x, -(depth + gap));
        }
        result.width = width;
        result
    }

    pub(super) fn operator(&self, node: &Node, style: Style) -> MathBox {
        let Node::Op { symbol, name, .. } = node else {
            return MathBox::default();
        };
        if let Some(name) = name {
            let mut text = self.text(name, style);
            text.is_glyph = false;
            return text;
        }
        let Some(ch) = *symbol else {
            return MathBox::default();
        };
        let c = self.constants();
        let glyph = if style.is_display() {
            let target = f32::from(c.display_operator_min_height()) * self.unit(style);
            self.stretched(ch, target, true, style)
        } else {
            self.glyph(ch, style)
        };
        let italic = glyph.italic;
        let axis = self.value(c.axis_height(), style);
        let dy = axis - (glyph.ascent - glyph.depth) / 2.0;
        let mut centered = glyph.raised(dy);
        centered.italic = italic;
        centered.is_glyph = false;
        centered
    }

    pub(super) fn fraction(
        &self,
        num: &[Node],
        den: &[Node],
        rule: bool,
        level: Option<Level>,
        delims: Option<(char, char)>,
        style: Style,
    ) -> MathBox {
        let c = self.constants();
        let style = level.map_or(style, |level| style.at(level));
        let num = self.list(num, style.num());
        let den = self.list(den, style.den());
        let axis = self.value(c.axis_height(), style);
        let display = style.is_display();
        let thickness = if rule {
            self.value(c.fraction_rule_thickness(), style)
        } else {
            0.0
        };

        let (mut up, mut down) = if !rule {
            if display {
                (
                    self.value(c.stack_top_display_style_shift_up(), style),
                    self.value(c.stack_bottom_display_style_shift_down(), style),
                )
            } else {
                (
                    self.value(c.stack_top_shift_up(), style),
                    self.value(c.stack_bottom_shift_down(), style),
                )
            }
        } else if display {
            (
                self.value(c.fraction_numerator_display_style_shift_up(), style),
                self.value(c.fraction_denominator_display_style_shift_down(), style),
            )
        } else {
            (
                self.value(c.fraction_numerator_shift_up(), style),
                self.value(c.fraction_denominator_shift_down(), style),
            )
        };
        if rule {
            let (num_gap, den_gap) = if display {
                (
                    self.value(c.fraction_num_display_style_gap_min(), style),
                    self.value(c.fraction_denom_display_style_gap_min(), style),
                )
            } else {
                (
                    self.value(c.fraction_numerator_gap_min(), style),
                    self.value(c.fraction_denominator_gap_min(), style),
                )
            };
            up = up.max(axis + thickness / 2.0 + num_gap + num.depth);
            down = down.max(den.ascent - (axis - thickness / 2.0) + den_gap);
        } else {
            let gap = if display {
                self.value(c.stack_display_style_gap_min(), style)
            } else {
                self.value(c.stack_gap_min(), style)
            };
            let have = (up - num.depth) - (den.ascent - down);
            if have < gap {
                up += (gap - have) / 2.0;
                down += (gap - have) / 2.0;
            }
        }

        let pad = 0.12 * self.em(style);
        let inner = num.width.max(den.width);
        let width = inner + pad * 2.0;
        let mut result = MathBox::default();
        let num_x = (width - num.width) / 2.0;
        let den_x = (width - den.width) / 2.0;
        result.add(num, num_x, up);
        result.add(den, den_x, -down);
        if rule {
            result.rule(pad, axis - thickness / 2.0, inner, thickness);
        }
        result.width = width;

        match delims {
            Some((left, right)) => self.wrap(Some(left), Some(right), result, style),
            None => result,
        }
    }

    pub(super) fn cover(&self, body: &MathBox, style: Style) -> f32 {
        let axis = self.value(self.constants().axis_height(), style);
        let half = (body.ascent - axis).max(body.depth + axis);
        let em = self.em(style);
        (half * 2.0 * 0.901).max(half * 2.0 - 0.5 * em)
    }

    pub(super) fn wrap(&self, left: Option<char>, right: Option<char>, body: MathBox, style: Style) -> MathBox {
        let target = self.cover(&body, style);
        let mut result = MathBox::default();
        let mut x = 0.0;
        let null = 0.12 * self.em(style);
        match left {
            Some(ch) => {
                let glyph = self.delimiter(ch, target, style);
                let width = glyph.width;
                result.add(glyph, x, 0.0);
                x += width;
            }
            None => x += null,
        }
        let width = body.width;
        result.add(body, x, 0.0);
        x += width;
        match right {
            Some(ch) => {
                let glyph = self.delimiter(ch, target, style);
                let width = glyph.width;
                result.add(glyph, x, 0.0);
                x += width;
            }
            None => x += null,
        }
        result.width = x;
        result
    }

    pub(super) fn fenced(&self, left: Option<char>, right: Option<char>, body: &[Node], style: Style) -> MathBox {
        let body = self.list(body, style);
        self.wrap(left, right, body, style)
    }

    pub(super) fn root(&self, index: Option<&[Node]>, body: &[Node], style: Style) -> MathBox {
        let c = self.constants();
        let body = self.list(body, style.cramped());
        let mut gap = if style.is_display() {
            self.value(c.radical_display_style_vertical_gap(), style)
        } else {
            self.value(c.radical_vertical_gap(), style)
        };
        let thickness = self.value(c.radical_rule_thickness(), style);
        let extra = self.value(c.radical_extra_ascender(), style);
        let target = body.ascent + body.depth + gap + thickness;
        let sign = self.stretched('√', target, true, style);
        let total = sign.ascent + sign.depth;
        if total > target {
            gap += (total - target) / 2.0;
        }
        let top = body.ascent + gap + thickness;
        let dy = top - sign.ascent;
        let sign = sign.raised(dy);
        let sign_width = sign.width;
        let sign_bottom = -sign.depth;

        let mut result = MathBox::default();
        let mut x = 0.0;
        if let Some(index) = index {
            let index = self.list(index, style.at(Level::ScriptScript));
            let before = self.value(c.radical_kern_before_degree(), style);
            let after = self.value(c.radical_kern_after_degree(), style);
            let raise = f32::from(c.radical_degree_bottom_raise_percent()) / 100.0 * total;
            let index_width = index.width;
            let index_depth = index.depth;
            result.add(index, before, sign_bottom + raise + index_depth);
            x = (before + index_width + after).max(0.0);
        }
        result.add(sign, x, 0.0);
        x += sign_width;
        let body_width = body.width;
        result.add(body, x, 0.0);
        result.rule(x, top - thickness, body_width, thickness);
        result.ascent = result.ascent.max(top + extra);
        result.width = x + body_width;
        result
    }

    pub(super) fn accent(&self, ch: char, wide: bool, body: &[Node], style: Style) -> MathBox {
        let c = self.constants();
        let base = self.list(body, style.cramped());
        let accent = if wide {
            self.stretched(ch, base.width, false, style)
        } else {
            self.glyph(ch, style)
        };
        let base_height = self.value(c.accent_base_height(), style);
        let lift = (base.ascent - base_height).max(0.0);
        let attach = base.accent_x.unwrap_or(base.width / 2.0);
        let accent_center = accent.accent_x.unwrap_or_else(|| ink_center(self, &accent));
        let width = base.width;
        let mut result = MathBox {
            italic: base.italic,
            ..MathBox::default()
        };
        result.add(base, 0.0, 0.0);
        result.add(accent, attach - accent_center, lift);
        result.width = width;
        result
    }

    pub(super) fn overline(&self, body: &[Node], style: Style) -> MathBox {
        let c = self.constants();
        let body = self.list(body, style.cramped());
        let gap = self.value(c.overbar_vertical_gap(), style);
        let thickness = self.value(c.overbar_rule_thickness(), style);
        let extra = self.value(c.overbar_extra_ascender(), style);
        let (width, ascent) = (body.width, body.ascent);
        let mut result = MathBox::default();
        result.add(body, 0.0, 0.0);
        result.rule(0.0, ascent + gap, width, thickness);
        result.ascent += extra;
        result.width = width;
        result
    }

    pub(super) fn underline(&self, body: &[Node], style: Style) -> MathBox {
        let c = self.constants();
        let body = self.list(body, style);
        let gap = self.value(c.underbar_vertical_gap(), style);
        let thickness = self.value(c.underbar_rule_thickness(), style);
        let extra = self.value(c.underbar_extra_descender(), style);
        let (width, depth) = (body.width, body.depth);
        let mut result = MathBox::default();
        result.add(body, 0.0, 0.0);
        result.rule(0.0, -(depth + gap + thickness), width, thickness);
        result.depth += extra;
        result.width = width;
        result
    }

    pub(super) fn brace(&self, over: bool, body: &[Node], style: Style) -> MathBox {
        let c = self.constants();
        let body = self.list(body, style);
        let ch = if over { '⏞' } else { '⏟' };
        let brace = self.stretched(ch, body.width, false, style);
        let gap = self.value(c.stretch_stack_gap_below_min(), style);
        let (width, ascent, depth) = (body.width, body.ascent, body.depth);
        let brace_width = brace.width;
        let x = (width - brace_width) / 2.0;
        let mut result = MathBox::default();
        result.add(body, (brace_width - width).max(0.0) / 2.0, 0.0);
        let y = if over {
            ascent + gap + brace.depth
        } else {
            -(depth + gap + brace.ascent)
        };
        result.add(brace, x.max(0.0), y);
        result.width = width.max(brace_width);
        result
    }

    pub(super) fn grid(&self, kind: GridKind, rows: &[Vec<Vec<Node>>], style: Style) -> MathBox {
        let cell_style = match kind {
            GridKind::Aligned => style.at(Level::Display),
            GridKind::Matrix(..) | GridKind::Cases if style.is_display() => style.at(Level::Text),
            GridKind::Matrix(..) | GridKind::Cases => style,
        };
        let em = self.em(style);
        let columns = rows.iter().map(Vec::len).max().unwrap_or(0);
        let cells: Vec<Vec<MathBox>> = rows
            .iter()
            .map(|row| {
                row.iter()
                    .enumerate()
                    .map(|(column, cell)| {
                        if kind == GridKind::Aligned && column % 2 == 1 {
                            let mut padded = vec![Node::Group(Vec::new())];
                            padded.extend(cell.iter().cloned());
                            self.list(&padded, cell_style)
                        } else {
                            self.list(cell, cell_style)
                        }
                    })
                    .collect()
            })
            .collect();
        let mut widths = vec![0.0_f32; columns];
        for row in &cells {
            for (width, cell) in widths.iter_mut().zip(row) {
                *width = width.max(cell.width);
            }
        }
        let gap_after = |column: usize| -> f32 {
            match kind {
                GridKind::Matrix(..) | GridKind::Cases => em,
                GridKind::Aligned if column % 2 == 1 => 2.0 * em,
                GridKind::Aligned => 0.0,
            }
        };

        let strut_ascent = 0.85 * em;
        let strut_depth = 0.35 * em;
        let gap = match kind {
            GridKind::Aligned => 0.25 * em,
            _ => 0.2 * em,
        };
        let mut result = MathBox::default();
        let mut y = 0.0;
        for (index, row) in cells.into_iter().enumerate() {
            let ascent = row.iter().map(|cell| cell.ascent).fold(strut_ascent, f32::max);
            let depth = row.iter().map(|cell| cell.depth).fold(strut_depth, f32::max);
            if index > 0 {
                y -= ascent + gap;
            }
            let mut x = 0.0;
            for (column, cell) in row.into_iter().enumerate() {
                let room = widths[column];
                let offset = match kind {
                    GridKind::Matrix(..) => (room - cell.width) / 2.0,
                    GridKind::Aligned if column % 2 == 0 => room - cell.width,
                    GridKind::Cases | GridKind::Aligned => 0.0,
                };
                result.add(cell, x + offset, y);
                x += room + gap_after(column);
            }
            y -= depth;
        }
        let total: f32 =
            widths.iter().sum::<f32>() + (0..columns.saturating_sub(1)).map(gap_after).sum::<f32>();
        result.width = total;

        let axis = self.value(self.constants().axis_height(), style);
        let middle = (result.ascent - result.depth) / 2.0;
        let grid = result.raised(axis - middle);
        match kind {
            GridKind::Matrix(None, None) | GridKind::Aligned => grid,
            GridKind::Matrix(left, right) => self.wrap(left, right, padded(grid, 0.2 * em), style),
            GridKind::Cases => self.wrap(Some('{'), None, padded(grid, 0.2 * em), style),
        }
    }
}
