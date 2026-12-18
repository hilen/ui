use std::mem::swap;

fn soften(mask: &[u8], width: usize, radius: f32) -> Vec<f32> {
    let height = mask.len() / width;
    let reach = radius.ceil() as usize;
    let sigma = (radius / 2.0).max(0.001);
    let weights: Vec<f32> = (0..=reach).map(|d| (-0.5 * (d as f32 / sigma).powi(2)).exp()).collect();
    let total = 2.0 * weights.iter().sum::<f32>() - 1.0;
    let mut source: Vec<f32> = mask.iter().map(|&value| f32::from(value) / 255.0).collect();
    let mut target = vec![0.0; mask.len()];
    for (length, count) in [(width, height), (height, width)] {
        for (line, row) in source.chunks_exact(length).enumerate() {
            for x in 0..length {
                let left = x.saturating_sub(reach);
                let right = (x + reach + 1).min(length);
                let sum: f32 = row[left..right].iter().enumerate()
                    .map(|(i, value)| weights[x.abs_diff(left + i)] * value)
                    .sum();
                target[x * count + line] = sum / total;
            }
        }
        swap(&mut source, &mut target);
    }
    source
}

fn widen(mask: &[u8], width: usize, radius: f32) -> Vec<f32> {
    let height = mask.len() / width;
    let reach = radius.ceil() as usize;
    let mut horizontal = vec![None; mask.len()];
    for (y, row) in mask.chunks_exact(width).enumerate() {
        for x in 0..width {
            let from = x.saturating_sub(reach);
            let to = (x + reach + 1).min(width);
            horizontal[y * width + x] = (from..to)
                .filter(|&i| row[i] > 0)
                .map(|i| (x.abs_diff(i) as f32, f32::from(row[i]) / 255.0))
                .min_by(|a, b| (a.0 - a.1).total_cmp(&(b.0 - b.1)));
        }
    }
    let mut out = vec![0.0; mask.len()];
    for (i, pixel) in out.iter_mut().enumerate() {
        let (x, y) = (i % width, i / width);
        let from = y.saturating_sub(reach);
        let to = (y + reach + 1).min(height);
        let mut best = 0.0_f32;
        for row in from..to {
            if let Some((dx, alpha)) = horizontal[row * width + x] {
                let dy = row.abs_diff(y) as f32;
                best = best.max(radius + alpha - (dx * dx + dy * dy).sqrt());
                if best >= 1.0 {
                    break;
                }
            }
        }
        *pixel = best.min(1.0);
    }
    out
}

pub fn spread(pixels: &mut [u8], width: usize, radius: f32) {
    let mask: Vec<u8> = pixels.chunks_exact(4).map(|p| p[0]).collect();
    let result = if radius > 0.0 {
        widen(&mask, width, radius)
    } else {
        soften(&mask, width, -radius)
    };
    for (pixel, alpha) in pixels.chunks_exact_mut(4).zip(result) {
        pixel[0] = (255.0 * alpha).round() as u8;
    }
}

pub fn darken(pixels: &mut [u8], width: usize, amount: f32) {
    let mask: Vec<u8> = pixels.chunks_exact(4).map(|p| p[0]).collect();
    for (i, dst) in pixels.chunks_exact_mut(4).enumerate() {
        let mut strongest = mask[i];
        if i % width > 0 {
            strongest = strongest.max(mask[i - 1]);
        }
        if i % width + 1 < width {
            strongest = strongest.max(mask[i + 1]);
        }
        if i >= width {
            strongest = strongest.max(mask[i - width]);
        }
        if i + width < mask.len() {
            strongest = strongest.max(mask[i + width]);
        }
        // Outside a glyph box only the samples inside the expanded quad receive ink.
        let coverage = if dst[3] == 0 { (amount * 4.0).round().min(4.0) / 4.0 } else { 1.0 };
        dst[0] = (f32::from(mask[i]) + f32::from(strongest - mask[i]) * amount.min(1.0) * coverage).round() as u8;
    }
}
