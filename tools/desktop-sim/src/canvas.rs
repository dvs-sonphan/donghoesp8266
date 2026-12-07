//! Minimal RGB canvas: anti-aliased thick polylines (review sheets), hard-edged discs (what the
//! TFT draws), text via fontdue, PNG output.

use std::path::Path;

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Rgb(pub u8, pub u8, pub u8);

impl Rgb {
    pub const fn hex(v: u32) -> Rgb {
        Rgb((v >> 16) as u8, (v >> 8) as u8, v as u8)
    }
    /// The colour as the ST7789 shows it (RGB565 round trip).
    pub fn rgb565(self) -> Rgb {
        let v = ((self.0 as u16 >> 3) << 11) | ((self.1 as u16 >> 2) << 5) | (self.2 as u16 >> 3);
        let (r, g, b) = ((v >> 11) & 31, (v >> 5) & 63, v & 31);
        Rgb(((r << 3) | (r >> 2)) as u8, ((g << 2) | (g >> 4)) as u8, ((b << 3) | (b >> 2)) as u8)
    }
}

pub struct Canvas {
    pub w: usize,
    pub h: usize,
    px: Vec<[f32; 3]>,
}

impl Canvas {
    pub fn new(w: usize, h: usize, bg: Rgb) -> Self {
        Canvas { w, h, px: vec![[bg.0 as f32, bg.1 as f32, bg.2 as f32]; w * h] }
    }

    pub fn blend(&mut self, x: i32, y: i32, c: Rgb, a: f32) {
        if x < 0 || y < 0 || x as usize >= self.w || y as usize >= self.h || a <= 0.0 {
            return;
        }
        let a = a.min(1.0);
        let p = &mut self.px[y as usize * self.w + x as usize];
        p[0] += (c.0 as f32 - p[0]) * a;
        p[1] += (c.1 as f32 - p[1]) * a;
        p[2] += (c.2 as f32 - p[2]) * a;
    }

    pub fn set(&mut self, x: i32, y: i32, c: Rgb) {
        self.blend(x, y, c, 1.0)
    }

    pub fn fill_rect(&mut self, x: i32, y: i32, w: i32, h: i32, c: Rgb) {
        for yy in y..y + h {
            for xx in x..x + w {
                self.set(xx, yy, c);
            }
        }
    }

    pub fn hline(&mut self, x0: i32, x1: i32, y: i32, c: Rgb) {
        for x in x0..=x1 {
            self.set(x, y, c);
        }
    }

    pub fn vline(&mut self, x: i32, y0: i32, y1: i32, c: Rgb) {
        for y in y0..=y1 {
            self.set(x, y, c);
        }
    }

    /// TFT_eSPI-style filled circle (no anti-aliasing).
    pub fn disc(&mut self, cx: i32, cy: i32, r: i32, c: Rgb) {
        for dy in -r..=r {
            for dx in -r..=r {
                if dx * dx + dy * dy <= r * r + r {
                    self.set(cx + dx, cy + dy, c);
                }
            }
        }
    }

    /// Anti-aliased thick polyline (round caps and joins).
    pub fn polyline(&mut self, pts: &[(f32, f32)], width: f32, c: Rgb) {
        if pts.is_empty() {
            return;
        }
        let r = width / 2.0;
        let (mut x0, mut y0, mut x1, mut y1) = (f32::MAX, f32::MAX, f32::MIN, f32::MIN);
        for &(x, y) in pts {
            x0 = x0.min(x);
            y0 = y0.min(y);
            x1 = x1.max(x);
            y1 = y1.max(y);
        }
        let (bx0, by0) = ((x0 - r - 2.0).floor() as i32, (y0 - r - 2.0).floor() as i32);
        let (bx1, by1) = ((x1 + r + 2.0).ceil() as i32, (y1 + r + 2.0).ceil() as i32);
        let bw = (bx1 - bx0 + 1) as usize;
        let mut cov = vec![0f32; bw * (by1 - by0 + 1) as usize];
        let segs: Vec<_> = if pts.len() == 1 { vec![(pts[0], pts[0])] } else { pts.windows(2).map(|w| (w[0], w[1])).collect() };
        for (a, b) in segs {
            let sx0 = (a.0.min(b.0) - r - 1.0).floor() as i32;
            let sx1 = (a.0.max(b.0) + r + 1.0).ceil() as i32;
            let sy0 = (a.1.min(b.1) - r - 1.0).floor() as i32;
            let sy1 = (a.1.max(b.1) + r + 1.0).ceil() as i32;
            let (dx, dy) = (b.0 - a.0, b.1 - a.1);
            let l2 = dx * dx + dy * dy;
            for y in sy0..=sy1 {
                for x in sx0..=sx1 {
                    let (px, py) = (x as f32 + 0.5, y as f32 + 0.5);
                    let t = if l2 > 0.0 { (((px - a.0) * dx + (py - a.1) * dy) / l2).clamp(0.0, 1.0) } else { 0.0 };
                    let (qx, qy) = (a.0 + t * dx - px, a.1 + t * dy - py);
                    let d = (qx * qx + qy * qy).sqrt();
                    let v = (r + 0.5 - d).clamp(0.0, 1.0);
                    let i = (y - by0) as usize * bw + (x - bx0) as usize;
                    if v > cov[i] {
                        cov[i] = v;
                    }
                }
            }
        }
        for (i, v) in cov.iter().enumerate() {
            if *v > 0.0 {
                self.blend(bx0 + (i % bw) as i32, by0 + (i / bw) as i32, c, *v);
            }
        }
    }

    /// Anti-aliased filled disc.
    pub fn dot(&mut self, cx: f32, cy: f32, r: f32, c: Rgb) {
        self.polyline(&[(cx, cy)], 2.0 * r, c);
    }

    /// Filled triangle (arrow heads), 4× supersampled.
    pub fn triangle(&mut self, p: [(f32, f32); 3], c: Rgb) {
        let x0 = p.iter().map(|q| q.0).fold(f32::MAX, f32::min).floor() as i32;
        let x1 = p.iter().map(|q| q.0).fold(f32::MIN, f32::max).ceil() as i32;
        let y0 = p.iter().map(|q| q.1).fold(f32::MAX, f32::min).floor() as i32;
        let y1 = p.iter().map(|q| q.1).fold(f32::MIN, f32::max).ceil() as i32;
        let edge = |a: (f32, f32), b: (f32, f32), x: f32, y: f32| (b.0 - a.0) * (y - a.1) - (b.1 - a.1) * (x - a.0);
        for y in y0..=y1 {
            for x in x0..=x1 {
                let mut n = 0;
                for s in 0..16 {
                    let (sx, sy) = (x as f32 + (s % 4) as f32 / 4.0 + 0.125, y as f32 + (s / 4) as f32 / 4.0 + 0.125);
                    let e = [edge(p[0], p[1], sx, sy), edge(p[1], p[2], sx, sy), edge(p[2], p[0], sx, sy)];
                    if e.iter().all(|v| *v >= 0.0) || e.iter().all(|v| *v <= 0.0) {
                        n += 1;
                    }
                }
                self.blend(x, y, c, n as f32 / 16.0);
            }
        }
    }

    /// Text with its top-left at (x, y); returns the width.
    pub fn text(&mut self, font: &fontdue::Font, s: &str, x: f32, y: f32, size: f32, c: Rgb) -> f32 {
        let asc = font.horizontal_line_metrics(size).map_or(size * 0.8, |m| m.ascent);
        let mut pen = x;
        for ch in s.chars() {
            let (m, bmp) = font.rasterize(ch, size);
            let gx = (pen + m.xmin as f32).round() as i32;
            let gy = (y + asc - m.height as f32 - m.ymin as f32).round() as i32;
            for j in 0..m.height {
                for i in 0..m.width {
                    self.blend(gx + i as i32, gy + j as i32, c, bmp[j * m.width + i] as f32 / 255.0);
                }
            }
            pen += m.advance_width;
        }
        pen - x
    }

    pub fn text_width(font: &fontdue::Font, s: &str, size: f32) -> f32 {
        s.chars().map(|c| font.metrics(c, size).advance_width).sum()
    }

    /// Paste another canvas at (x, y), scaled up by an integer factor (nearest).
    pub fn blit(&mut self, src: &Canvas, x: i32, y: i32, k: usize) {
        for sy in 0..src.h {
            for sx in 0..src.w {
                let p = src.px[sy * src.w + sx];
                let c = Rgb(p[0] as u8, p[1] as u8, p[2] as u8);
                for j in 0..k {
                    for i in 0..k {
                        self.set(x + (sx * k + i) as i32, y + (sy * k + j) as i32, c);
                    }
                }
            }
        }
    }

    pub fn to_rgb8(&self) -> Vec<u8> {
        self.px.iter().flat_map(|p| p.iter().map(|v| v.round().clamp(0.0, 255.0) as u8)).collect()
    }

    pub fn encode_png(&self) -> Vec<u8> {
        let mut out = Vec::new();
        {
            let mut enc = png::Encoder::new(&mut out, self.w as u32, self.h as u32);
            enc.set_color(png::ColorType::Rgb);
            enc.set_depth(png::BitDepth::Eight);
            let mut wr = enc.write_header().expect("png header");
            wr.write_image_data(&self.to_rgb8()).expect("png data");
        }
        out
    }

    pub fn save_png(&self, path: &Path) -> std::io::Result<()> {
        std::fs::write(path, self.encode_png())
    }
}
