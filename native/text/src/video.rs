use std::{
    ffi::{CStr, CString, c_char, c_void},
    io::Read,
    process::{Command, Stdio},
    ptr::{null, null_mut},
    sync::Arc,
};

use anyhow::{Context, Result, bail, ensure};

unsafe extern "C" {
    fn hl_video_rgba(bytes: *const u8, count: usize, width: i32, height: i32) -> *mut c_void;
}

struct Video {
    width: usize,
    height: usize,
    rate: f64,
    duration: f64,
    decoder: CString,
    frames: Vec<u8>,
    sound: Vec<u8>,
    wide: bool,
    matrix: String,
    transfer: String,
    full_range: bool,
}

fn read_output(command: &mut Command, limit: u64) -> Result<Vec<u8>> {
    let mut child = command.stdout(Stdio::piped()).stdin(Stdio::null()).spawn()?;
    let mut bytes = Vec::new();
    let pipe = child.stdout.take().context("missing output pipe")?;
    let result = pipe.take(limit + 1).read_to_end(&mut bytes);
    let status = child.wait()?;
    result?;
    ensure!(bytes.len() as u64 <= limit, "clip exceeds the decode budget");
    ensure!(status.success(), "decoder stopped with {status}");
    Ok(bytes)
}

impl Video {
    fn open(path: &str, track: i32) -> Result<Self> {
        let probe = Command::new("ffprobe")
            .args(["-v", "error", "-protocol_whitelist", "file", "-show_entries",
                "stream=codec_name,codec_type,width,height,pix_fmt,color_range,color_space,color_transfer,avg_frame_rate,duration:format=duration",
                "-of", "default", "-i", path])
            .output()?;
        ensure!(probe.status.success(), "cannot probe video");
        let text = String::from_utf8(probe.stdout)?;
        let stream = text.split("[STREAM]").find(|s| s.contains("codec_type=video")).context("no video stream")?;
        let get = |key: &str| stream.lines().find_map(|line| line.strip_prefix(key)).unwrap_or("");
        let codec = get("codec_name=");
        let width = get("width=").parse::<usize>()?;
        let height = get("height=").parse::<usize>()?;
        ensure!(width > 0 && height > 0 && width <= 16384 && height <= 16384, "invalid dimensions");
        let (num, den) = get("avg_frame_rate=").split_once('/').context("no frame rate")?;
        let rate = num.parse::<f64>()? / den.parse::<f64>()?;
        ensure!(rate.is_finite() && rate > 0.0, "invalid rate");
        let wide = get("pix_fmt=").contains("10");
        let format = if wide { "yuv420p10le" } else { "yuv420p" };
        let mut decode = Command::new("ffmpeg");
        decode.args(["-nostdin", "-v", "error", "-protocol_whitelist", "file"]);
        let decoder = if codec == "av1" {
            decode.args(["-c:v", "libdav1d"]);
            "libdav1d"
        } else {
            codec
        };
        decode.args(["-i", path, "-map", "0:v:0", "-fps_mode", "passthrough", "-f", "rawvideo", "-pix_fmt", format, "-"]);
        let frames = read_output(&mut decode, 256 << 20)?;
        let sound = if text.contains("codec_type=audio") {
            let mut audio = Command::new("ffmpeg");
            let selection = if track < 0 { "0:a:0".to_owned() } else { format!("0:{track}") };
            audio.args(["-nostdin", "-v", "error", "-protocol_whitelist", "file", "-i", path, "-map", &selection,
                "-ac", "2", "-ar", "48000", "-f", "s16le", "-"]);
            read_output(&mut audio, 64 << 20)?
        } else {
            Vec::new()
        };
        let video = Self {
            width, height, rate, decoder: CString::new(decoder)?, frames, sound, wide,
            duration: text.lines().rev().filter_map(|line| line.strip_prefix("duration=")?.parse().ok()).next().unwrap_or(0.0),
            matrix: get("color_space=").to_owned(),
            transfer: get("color_transfer=").to_owned(),
            full_range: get("color_range=") == "pc",
        };
        if video.count() == 0 { bail!("no frames") }
        Ok(video)
    }

    fn stride(&self) -> usize {
        (self.width * self.height + 2 * self.width.div_ceil(2) * self.height.div_ceil(2)) * if self.wide { 2 } else { 1 }
    }

    fn count(&self) -> usize {
        self.frames.len() / self.stride()
    }

    fn pixels(&self, index: usize, w: usize, h: usize) -> Vec<u8> {
        let frame = &self.frames[index * self.stride()..];
        let sample = |i: usize| {
            if self.wide {
                f32::from(u16::from_le_bytes([frame[2 * i], frame[2 * i + 1]]))
            } else {
                f32::from(frame[i])
            }
        };
        let luma = self.width * self.height;
        let cw = self.width.div_ceil(2);
        let chroma = cw * self.height.div_ceil(2);
        let (black, center, range, span) = match (self.wide, self.full_range) {
            (true, false) => (64.0, 512.0, 876.0, 896.0),
            (true, true) => (0.0, 512.0, 1023.0, 1023.0),
            (false, false) => (16.0, 127.5, 219.0, 224.0),
            (false, true) => (0.0, 127.5, 255.0, 255.0),
        };
        let mut pixels = Vec::with_capacity(w * h * 4);
        for row in 0..h {
            let sy = row * self.height / h;
            for col in 0..w {
                let sx = col * self.width / w;
                let uv = luma + sy / 2 * cw + sx / 2;
                let y = (sample(sy * self.width + sx) - black) / range;
                let adjacent = |i: usize, n: usize| {
                    if i % 2 == 0 { (i / 2).saturating_sub(1) } else { (i / 2 + 1).min(n - 1) }
                };
                let nx = adjacent(sx, cw);
                let ny = adjacent(sy, self.height.div_ceil(2));
                let filtered = |base: usize| {
                    let a = sample(base + uv) * 9.0;
                    let b = sample(base + luma + sy / 2 * cw + nx) * 3.0;
                    let c = sample(base + luma + ny * cw + sx / 2) * 3.0;
                    let d = sample(base + luma + ny * cw + nx);
                    ((a + b + c + d) / 16.0 - center) / span
                };
                let u = filtered(0);
                let v = filtered(chroma);
                let signal = match self.matrix.as_str() {
                    "bt2020nc" => [y + 1.4746 * v, y - 0.164553 * u - 0.571353 * v, y + 1.8814 * u],
                    "smpte170m" | "bt470bg" => [y + 1.402 * v, y - 0.344136 * u - 0.714136 * v, y + 1.772 * u],
                    _ => [y + 1.5748 * v, y - 0.187324 * u - 0.468124 * v, y + 1.8556 * u],
                };
                let rgb = match self.transfer.as_str() {
                    "smpte2084" => narrow(tone_map(signal.map(pq_light))),
                    "arib-std-b67" => {
                        let scene = signal.map(hlg_scene);
                        let l = 0.2627 * scene[0] + 0.678 * scene[1] + 0.0593 * scene[2];
                        narrow(tone_map(scene.map(|v| v * 0.1 * l.max(0.000001).powf(0.2))))
                    }
                    _ if self.matrix == "bt2020nc" => narrow(signal.map(|v| v.clamp(0.0, 1.0).powf(2.4))),
                    _ => signal,
                };
                pixels.extend_from_slice(&rgb.map(|c| (c.clamp(0.0, 1.0) * 255.0).round() as u8));
                pixels.push(255);
            }
        }
        pixels
    }
}

fn hlg_scene(e: f32) -> f32 {
    if e <= 0.5 { e * e / 3.0 } else { (((e - 0.55991073) / 0.17883277).exp() + 0.28466892) / 12.0 }
}

fn pq_light(signal: f32) -> f32 {
    let p = signal.max(0.0).powf(1.0 / 78.84375);
    ((p - 0.8359375).max(0.0) / (18.8515625 - 18.6875 * p)).powf(16384.0 / 2610.0)
}

fn light_pq(light: f32) -> f32 {
    let p = light.max(0.0).powf(2610.0 / 16384.0);
    ((0.8359375 + 18.8515625 * p) / (1.0 + 18.6875 * p)).powf(78.84375)
}

fn tone_map(light: [f32; 3]) -> [f32; 3] {
    let brightest = light.into_iter().fold(0.0_f32, f32::max);
    if brightest <= 0.0 { return [0.0; 3] }
    let source = light_pq(0.1);
    let peak = light_pq(0.0203) / source;
    let knee = 1.5 * peak - 0.5;
    let e = (light_pq(brightest) / source).clamp(0.0, 1.0);
    let mapped = if e > knee {
        let t = (e - knee) / (1.0 - knee);
        knee + t * (1.0 - t).powi(2) * (1.0 - knee) + (peak - knee) * t * t * (3.0 - 2.0 * t)
    } else { e };
    light.map(|c| c * pq_light(mapped * source) / (0.0203 * brightest))
}

fn narrow([r, g, b]: [f32; 3]) -> [f32; 3] {
    [
        1.6605 * r - 0.5876 * g - 0.0728 * b,
        -0.1246 * r + 1.1329 * g - 0.0083 * b,
        -0.0182 * r - 0.1006 * g + 1.1187 * b,
    ].map(|v| v.clamp(0.0, 1.0).powf(1.0 / 2.4))
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_video_open(path: *const c_char, track: i32) -> *const Video {
    let path = unsafe { CStr::from_ptr(path) }.to_string_lossy();
    match Video::open(&path, track) {
        Ok(video) => Arc::into_raw(Arc::new(video)),
        Err(error) => {
            eprintln!("video: {error}");
            null()
        }
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_video_retain(video: *const Video) {
    unsafe { Arc::increment_strong_count(video) }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_video_drop(video: *const Video) {
    unsafe { Arc::decrement_strong_count(video) }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_video_decoder(video: &Video) -> *const c_char {
    video.decoder.as_ptr()
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_video_info(video: &Video, field: i32) -> f64 {
    match field {
        0 => video.width as f64,
        1 => video.height as f64,
        2 => video.rate,
        3 => video.duration,
        4 => video.count() as f64,
        5 => (video.sound.len() / 4) as f64,
        _ => 0.0,
    }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_video_frame(video: &Video, index: i64, width: i32, height: i32) -> *mut c_void {
    if index < 0 || index as usize >= video.count() || width <= 0 || height <= 0 || width > 16384 || height > 16384 {
        return null_mut();
    }
    let pixels = video.pixels(index as usize, width as usize, height as usize);
    unsafe { hl_video_rgba(pixels.as_ptr(), pixels.len(), width, height) }
}

#[unsafe(no_mangle)]
unsafe extern "C" fn hl_pcm_data(video: &Video, bytes: &mut usize) -> *const u8 {
    *bytes = video.sound.len();
    video.sound.as_ptr()
}
