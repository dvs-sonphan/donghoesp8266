//! Drawing composed lines: stroke polylines from the core animator, the ô ly grid, colours.

use vnch_writing::animator::{Animator, Pen};
use vnch_writing::compose::Line;
use vnch_writing::glyphs::Kind;
use vnch_writing::{UNIT, Y_MAX, Y_MIN};

use crate::canvas::{Canvas, Rgb};

// Old school-notebook palette (spec §3.2).
pub const PAPER: Rgb = Rgb::hex(0xFDF8EC);
pub const LINE_THIN: Rgb = Rgb::hex(0xC2D4E6);
pub const LINE_BASE: Rgb = Rgb::hex(0x5D7FA0);
pub const GHOST: Rgb = Rgb::hex(0xD6E1EC);
pub const PEN_DOT: Rgb = Rgb::hex(0xE53935);
pub const MULTI: [Rgb; 3] = [Rgb::hex(0x1B5E9E), Rgb::hex(0xD96B27), Rgb::hex(0x2E8B57)];
pub const DIACRITIC: Rgb = Rgb::hex(0xC83232);
pub const PURPLE: Rgb = Rgb::hex(0x4B2A7B);
pub const BLUE: Rgb = Rgb::hex(0x164A8A);

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Ink {
    Multi,
    Purple,
    Blue,
}

impl Ink {
    pub fn parse(s: &str) -> Option<Ink> {
        match s {
            "multi" => Some(Ink::Multi),
            "purple" => Some(Ink::Purple),
            "blue" => Some(Ink::Blue),
            _ => None,
        }
    }
    pub fn name(self) -> &'static str {
        match self {
            Ink::Multi => "multi",
            Ink::Purple => "purple",
            Ink::Blue => "blue",
        }
    }
    /// Colour of a stroke: body strokes by their number in the letter, marks / tones red.
    pub fn colour(self, s: &StrokePath) -> Rgb {
        match self {
            Ink::Purple => PURPLE,
            Ink::Blue => BLUE,
            Ink::Multi if s.diacritic => DIACRITIC,
            Ink::Multi => MULTI[s.stroke as usize % 3],
        }
    }
}

/// One stroke as the pen travels it, in glyph units (y up).
#[derive(Clone, Debug)]
pub struct StrokePath {
    pub stroke: u8,
    /// Index of the item (glyph) this stroke belongs to, and whether that item is a letter.
    pub item: u8,
    pub letter: bool,
    pub diacritic: bool,
    pub pts: Vec<(f32, f32)>,
}

/// All strokes of a line in writing order, sampled every `step16` / 16 units.
pub fn stroke_paths(line: &Line, slant: u8, step16: i32) -> Vec<StrokePath> {
    let items: Vec<_> = line.items().collect();
    let mut out: Vec<StrokePath> = Vec::new();
    let mut anim = Animator::new(line, slant, step16);
    for ev in anim.by_ref() {
        match ev {
            Pen::Down { x, y, item, stroke } => {
                let k = items[item as usize].glyph.kind;
                out.push(StrokePath {
                    stroke,
                    item,
                    letter: matches!(k, Kind::Letter),
                    diacritic: matches!(k, Kind::Mark | Kind::Tone),
                    pts: vec![(x as f32 / 16.0, y as f32 / 16.0)],
                })
            }
            Pen::To { x, y } => {
                if let Some(s) = out.last_mut() {
                    s.pts.push((x as f32 / 16.0, y as f32 / 16.0))
                }
            }
            Pen::Up => {}
        }
    }
    assert!(anim.error.is_none(), "path error {:?}", anim.error);
    out
}

/// Horizontal extent (glyph units) of the strokes, for centring.
pub fn x_extent(paths: &[StrokePath]) -> (f32, f32) {
    let mut lo = f32::MAX;
    let mut hi = f32::MIN;
    for p in paths {
        for q in &p.pts {
            lo = lo.min(q.0);
            hi = hi.max(q.0);
        }
    }
    if lo > hi {
        (0.0, 0.0)
    } else {
        (lo, hi)
    }
}

/// Maps glyph units to pixels: px = ox + x * s, py = base - y * s.
#[derive(Clone, Copy, Debug)]
pub struct View {
    pub ox: f32,
    pub base: f32,
    pub s: f32,
}

impl View {
    pub fn px(&self, p: (f32, f32)) -> (f32, f32) {
        (self.ox + p.0 * self.s, self.base - p.1 * self.s)
    }
}

/// ô ly grid between x0..x1 (pixels): thin line every ô ly from Y_MIN to Y_MAX, đường kẻ 1 bold,
/// vertical lines every 4 ô ly (the big squares of a vở 4 ô ly are 4 ô ly wide and tall).
pub fn grid(c: &mut Canvas, v: View, x0: i32, x1: i32, y_lo: i32, y_hi: i32, vertical_from: f32) {
    let mut y = Y_MIN;
    while y <= Y_MAX {
        let py = (v.base - y as f32 * v.s).round() as i32;
        if py >= y_lo && py <= y_hi {
            if y == 0 {
                c.hline(x0, x1, py, LINE_BASE);
                c.hline(x0, x1, py + 1, LINE_BASE);
            } else {
                c.hline(x0, x1, py, LINE_THIN);
            }
        }
        y += UNIT;
    }
    let top = (v.base - Y_MAX as f32 * v.s).round() as i32;
    let bot = (v.base - Y_MIN as f32 * v.s).round() as i32;
    let step = 4.0 * UNIT as f32 * v.s;
    let mut x = vertical_from;
    while x > x0 as f32 {
        x -= step;
    }
    x += step;
    while x <= x1 as f32 {
        c.vline(x.round() as i32, top.max(y_lo), bot.min(y_hi), LINE_THIN);
        x += step;
    }
}

/// Review rendering: anti-aliased strokes, red start dots with stroke numbers, arrow heads.
pub fn draw_review(c: &mut Canvas, font: &fontdue::Font, paths: &[StrokePath], v: View, width: f32, ink: Ink, marks: bool) {
    for s in paths {
        let pts: Vec<_> = s.pts.iter().map(|p| v.px(*p)).collect();
        c.polyline(&pts, width, ink.colour(s));
    }
    if !marks {
        return;
    }
    let mut n = 0;
    for s in paths {
        n += 1;
        let pts: Vec<_> = s.pts.iter().map(|p| v.px(*p)).collect();
        // arrow head at the end, along the last few units of travel
        let travel: f32 = pts.windows(2).map(|w| ((w[1].0 - w[0].0).powi(2) + (w[1].1 - w[0].1).powi(2)).sqrt()).sum();
        if pts.len() >= 3 && travel > width * 4.0 {
            let end = pts[pts.len() - 1];
            let back = pts[pts.len().saturating_sub(4)];
            let (dx, dy) = (end.0 - back.0, end.1 - back.1);
            let l = (dx * dx + dy * dy).sqrt();
            if l > 0.5 {
                let (ux, uy) = (dx / l, dy / l);
                let a = width * 1.6;
                let tip = (end.0 + ux * a * 0.9, end.1 + uy * a * 0.9);
                let b = (end.0 - uy * a * 0.6, end.1 + ux * a * 0.6);
                let d = (end.0 + uy * a * 0.6, end.1 - ux * a * 0.6);
                c.triangle([tip, b, d], ink.colour(s));
            }
        }
        let p0 = pts[0];
        c.dot(p0.0, p0.1, width * 0.75, PEN_DOT);
        if paths.len() > 1 {
            let label = n.to_string();
            let size = (width * 2.6).max(10.0);
            c.text(font, &label, p0.0 - size * 0.9, p0.1 - size * 1.1, size, PEN_DOT);
        }
    }
}
