//! The 240×320 ST7789 screen in SCREEN_WRITE mode, drawn the way the firmware will draw it:
//! RGB565 colours, no anti-aliasing, the pen as `fillCircle` discs along the animator's points
//! (spec §3.2–3.3). Header 0..36 (fish bar, session clock), writing area 36..288, footer 288..320.

use vnch_writing::compose::Line;
use vnch_writing::{Y_MAX, Y_MIN};

use crate::canvas::{Canvas, Rgb};
use crate::render::{self, Ink, StrokePath, View, GHOST, PAPER, PEN_DOT};

pub const W: usize = 240;
pub const H: usize = 320;
pub const HEAD: i32 = 36;
pub const FOOT: i32 = 288;

pub const FISH_ON: Rgb = Rgb::hex(0xF08A24);
pub const FISH_OFF: Rgb = Rgb::hex(0xC9BFA8);
pub const TEXT: Rgb = Rgb::hex(0x4A4036);

#[derive(Clone, Debug)]
pub struct Frame<'a> {
    pub line: &'a Line,
    pub slant: u8,
    pub ink: Ink,
    pub fish: u8,
    pub goal: u8,
    /// Session clock shown in the header (ms left of the writing period), None = hidden.
    pub clock_ms: Option<u32>,
    /// How many pen points of the animation are drawn (usize::MAX = all).
    pub progress: usize,
    /// Memory mode: the model is hidden (grid only, "?" in the corner).
    pub hidden: bool,
}

/// Screen layout of a line: scale and origin so it fits the writing area, centred.
pub struct Layout {
    pub view: View,
    /// Pen points 2 px apart (step in 1/16 units) and pen radius in pixels.
    pub step16: i32,
    pub pen_r: i32,
}

pub fn layout(line: &Line, slant: u8) -> Layout {
    let paths = render::stroke_paths(line, slant, 16);
    let (lo, hi) = render::x_extent(&paths);
    let band = (Y_MAX - Y_MIN) as f32;
    let area_h = (FOOT - HEAD) as f32;
    let s = (area_h / (band + 12.0)).min((W as f32 - 20.0) / (hi - lo).max(1.0));
    let base = HEAD as f32 + (area_h - band * s) / 2.0 + Y_MAX as f32 * s;
    let ox = (W as f32 - (hi - lo) * s) / 2.0 - lo * s;
    let pen_r = ((2.5 * s).round() as i32).clamp(1, 2);
    Layout { view: View { ox, base, s }, step16: ((2.0 / s) * 16.0).round() as i32, pen_r }
}

/// The pen points of the whole animation for this layout (what the firmware ticks through).
pub fn pen_points(line: &Line, slant: u8, l: &Layout) -> Vec<StrokePath> {
    render::stroke_paths(line, slant, l.step16)
}

pub fn total_points(paths: &[StrokePath]) -> usize {
    paths.iter().map(|p| p.pts.len()).sum()
}

fn fish(c: &mut Canvas, cx: i32, cy: i32, on: bool) {
    let col = if on { FISH_ON } else { FISH_OFF };
    // body: ellipse 16×10, tail: triangle, eye
    for dy in -5i32..=5 {
        for dx in -8i32..=8 {
            if dx * dx * 25 + dy * dy * 64 <= 1600 {
                let inner = dx * dx * 16 + dy * dy * 49 <= 784;
                if on || !inner {
                    c.set(cx + dx, cy + dy, col);
                }
            }
        }
    }
    for dx in 0..7 {
        for dy in -dx / 2 - 1..=dx / 2 + 1 {
            c.set(cx - 8 - 5 + dx, cy + dy, col);
        }
    }
    c.fill_rect(cx + 3, cy - 2, 2, 2, if on { Rgb::hex(0x3A2A1A) } else { col });
}

pub fn render(f: &Frame, font: &fontdue::Font) -> Canvas {
    let q = |c: Rgb| c.rgb565();
    let mut c = Canvas::new(W, H, q(PAPER));
    // header
    c.fill_rect(0, 0, W as i32, HEAD, q(Rgb::hex(0xF6EEDC)));
    c.hline(0, W as i32 - 1, HEAD - 1, q(Rgb::hex(0xE2D6BC)));
    let goal = f.goal.clamp(3, 8) as i32;
    let gap = if goal > 6 { 20 } else { 24 };
    for i in 0..goal {
        fish(&mut c, 22 + i * gap, 18, (i as u8) < f.fish);
    }
    if let Some(ms) = f.clock_ms {
        let s = ms / 1000;
        let t = format!("{:02}:{:02}", s / 60, s % 60);
        let w = Canvas::text_width(font, &t, 17.0);
        c.text(font, &t, W as f32 - 8.0 - w, 8.0, 17.0, q(TEXT));
    }
    // writing area
    let l = layout(f.line, f.slant);
    render::grid(&mut c, l.view, 0, W as i32 - 1, HEAD, FOOT - 1, l.view.ox);
    let paths = pen_points(f.line, f.slant, &l);
    if f.hidden {
        c.text(font, "?", W as f32 - 22.0, HEAD as f32 + 4.0, 20.0, q(PEN_DOT));
    } else {
        for p in &paths {
            for pt in &p.pts {
                let (x, y) = l.view.px(*pt);
                c.disc(x.round() as i32, y.round() as i32, l.pen_r, q(GHOST));
            }
        }
        let mut n = 0usize;
        let mut last = None;
        'outer: for p in &paths {
            for pt in &p.pts {
                if n >= f.progress {
                    break 'outer;
                }
                let (x, y) = l.view.px(*pt);
                c.disc(x.round() as i32, y.round() as i32, l.pen_r, q(f.ink.colour(p)));
                last = Some((x.round() as i32, y.round() as i32));
                n += 1;
            }
        }
        if f.progress < total_points(&paths) {
            if let Some((x, y)) = last {
                c.disc(x, y, 4, q(PEN_DOT));
            } else if let Some(p) = paths.first() {
                // nothing drawn yet: blink the starting point
                let (x, y) = l.view.px(p.pts[0]);
                c.disc(x.round() as i32, y.round() as i32, 4, q(PEN_DOT));
            }
        }
    }
    // footer: ink dots, slant icon
    c.fill_rect(0, FOOT, W as i32, H as i32 - FOOT, q(Rgb::hex(0xF6EEDC)));
    c.hline(0, W as i32 - 1, FOOT, q(Rgb::hex(0xE2D6BC)));
    let inks: Vec<Rgb> = match f.ink {
        Ink::Multi => render::MULTI.to_vec(),
        Ink::Purple => vec![render::PURPLE],
        Ink::Blue => vec![render::BLUE],
    };
    for (i, col) in inks.iter().enumerate() {
        c.disc(16 + i as i32 * 16, FOOT + 16, 5, q(*col));
    }
    // slant icon: a short stroke, upright or leaning 15°
    let (x0, y0, y1) = (W as i32 - 24, FOOT + 8, FOOT + 24);
    for y in y0..=y1 {
        let dx = if f.slant != 0 { ((y1 - y) * 27 / 100) as f32 } else { 0.0 };
        c.disc(x0 + dx.round() as i32, y, 1, q(TEXT));
    }
    c
}
