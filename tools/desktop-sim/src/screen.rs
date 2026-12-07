//! The 240×320 ST7789 screen in SCREEN_WRITE mode, drawn the way the firmware will draw it:
//! RGB565 colours, no anti-aliasing, the pen as `fillCircle` discs along the animator's points
//! (spec §3.2–3.3). Header 0..36 (fish bar, session clock), writing area 36..288, footer 288..320.

use vnch_writing::compose::Line;
use vnch_writing::{UNIT, Y_MAX, Y_MIN};
use vnch_writing::layout::{layout as core_layout, Layout as CoreLayout};

use crate::canvas::{Canvas, Rgb};
use crate::render::{self, Ink, StrokePath, GHOST, PAPER, PEN_DOT};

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
    /// Light connectors between the letters of a word (lesson stages 3-4).
    pub ligatures: bool,
}

/// Screen layout of a line (integer, shared with the firmware: `vnch_writing::layout`).
pub struct Layout {
    pub core: CoreLayout,
    pub step16: i32,
    pub pen_r: i32,
}

pub fn layout(line: &Line, slant: u8) -> Layout {
    let c = core_layout(line, slant);
    Layout {
        core: c,
        step16: c.step16,
        pen_r: c.pen_r,
    }
}

impl Layout {
    /// Pixel of a pen point (glyph units as f32, exact multiples of 1/16).
    pub fn px(&self, p: (f32, f32)) -> (i32, i32) {
        self.core.px((p.0 * 16.0).round() as i32, (p.1 * 16.0).round() as i32)
    }
}

/// The pen points of the whole animation for this layout (what the firmware ticks through).
pub fn pen_points(line: &Line, slant: u8, l: &Layout) -> Vec<StrokePath> {
    render::stroke_paths(line, slant, l.step16)
}

pub fn total_points(paths: &[StrokePath]) -> usize {
    paths.iter().map(|p| p.pts.len()).sum()
}

/// The ô ly grid exactly as the firmware draws it (integer layout): a thin line every ô ly from
/// Y_MIN to Y_MAX, the baseline (y = 0) bold 2 px, vertical lines every 4 ô ly.
fn grid(c: &mut Canvas, l: &CoreLayout) {
    let q = |c: Rgb| c.rgb565();
    let mut y = Y_MIN;
    while y <= Y_MAX {
        let py = l.px(0, y as i32 * 16).1;
        if (HEAD..FOOT).contains(&py) {
            if y == 0 {
                c.hline(0, W as i32 - 1, py, q(render::LINE_BASE));
                c.hline(0, W as i32 - 1, py + 1, q(render::LINE_BASE));
            } else {
                c.hline(0, W as i32 - 1, py, q(render::LINE_THIN));
            }
        }
        y += UNIT;
    }
    let top = l.px(0, Y_MAX as i32 * 16).1.max(HEAD);
    let bot = l.px(0, Y_MIN as i32 * 16).1.min(FOOT - 1);
    for k in -8..=8 {
        let x = l.px(k * 4 * UNIT as i32 * 16, 0).0;
        if (0..W as i32).contains(&x) {
            c.vline(x, top, bot, q(render::LINE_THIN));
        }
    }
}

/// Thin on the way up, thick on the way down when slanted (screen y grows downward).
fn radius_at(l: &Layout, slant: u8, y: i32, prev_y: i32) -> i32 {
    if slant != 0 && l.pen_r >= 2 && y <= prev_y {
        l.pen_r - 1
    } else {
        l.pen_r
    }
}

/// Bresenham, like TFT_eSPI::drawLine.
fn line(c: &mut Canvas, x0: i32, y0: i32, x1: i32, y1: i32, col: Rgb) {
    let (dx, dy) = ((x1 - x0).abs(), -(y1 - y0).abs());
    let (sx, sy) = (if x0 < x1 { 1 } else { -1 }, if y0 < y1 { 1 } else { -1 });
    let (mut x, mut y, mut err) = (x0, y0, dx + dy);
    loop {
        c.set(x, y, col);
        if x == x1 && y == y1 {
            break;
        }
        let e2 = 2 * err;
        if e2 >= dy {
            err += dy;
            x += sx;
        }
        if e2 <= dx {
            err += dx;
            y += sy;
        }
    }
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
    grid(&mut c, &l.core);
    let paths = pen_points(f.line, f.slant, &l);
    if f.hidden {
        c.text(font, "?", W as f32 - 22.0, HEAD as f32 + 4.0, 20.0, q(PEN_DOT));
    } else {
        if f.ligatures && f.line.letters >= 2 {
            let items: Vec<_> = f.line.items().collect();
            let mut prev: Option<(u8, (i32, i32))> = None;
            for p in paths.iter().filter(|p| p.letter) {
                let first = l.px(p.pts[0]);
                if let Some((item, end)) = prev {
                    if item != p.item {
                        let (a, b) = (&items[item as usize], &items[p.item as usize]);
                        let gap = b.x as i32 - (a.x as i32 + a.glyph.advance as i32);
                        if gap < (vnch_writing::compose::SPACE as i32) / 2 && (first.0 - end.0).abs() <= 40 && (first.1 - end.1).abs() <= 40 {
                            line(&mut c, end.0, end.1, first.0, first.1, q(GHOST));
                        }
                    }
                }
                prev = Some((p.item, l.px(*p.pts.last().unwrap())));
            }
        }
        for p in &paths {
            let mut py = 0;
            for (i, pt) in p.pts.iter().enumerate() {
                let (x, y) = l.px(*pt);
                if i == 0 {
                    py = y;
                }
                c.disc(x, y, radius_at(&l, f.slant, y, py), q(GHOST));
                py = y;
            }
        }
        let mut n = 0usize;
        let mut last = None;
        'outer: for p in &paths {
            let mut py = 0;
            for (i, pt) in p.pts.iter().enumerate() {
                if n >= f.progress {
                    break 'outer;
                }
                let (x, y) = l.px(*pt);
                if i == 0 {
                    py = y;
                }
                c.disc(x, y, radius_at(&l, f.slant, y, py), q(f.ink.colour(p)));
                py = y;
                last = Some((x, y));
                n += 1;
            }
        }
        if f.progress < total_points(&paths) {
            if let Some((x, y)) = last {
                c.disc(x, y, 4, q(PEN_DOT));
            } else if let Some(p) = paths.first() {
                // nothing drawn yet: blink the starting point
                let (x, y) = l.px(p.pts[0]);
                c.disc(x, y, 4, q(PEN_DOT));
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
