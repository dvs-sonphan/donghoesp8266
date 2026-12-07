//! Screen layout of a composed line on the 240×320 TFT, integer only: the firmware and the
//! simulator place every pen point on the same pixel. Writing area is rows `HEAD..FOOT`.
//!
//! Fixed point: `s` is pixels per glyph unit in Q16; `ox` / `base` are in 1/256 pixel. A pen
//! point (x16, y16) in 1/16 glyph units maps to `ox + x16 * s / 4096` (1/256 px). All values
//! fit i32 (x16 <= ~11 000, s <= 61 600); division truncates toward zero, `>> 8` floors.

use crate::animator::{Animator, Pen};
use crate::compose::Line;
use crate::{Y_MAX, Y_MIN};

pub const W: i32 = 240;
pub const HEAD: i32 = 36;
pub const FOOT: i32 = 288;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Layout {
    pub ox: i32,
    pub base: i32,
    pub s: i32,
    /// Pen points about 2 px apart, in 1/16 glyph units.
    pub step16: i32,
    /// Pen radius in pixels (1..=2).
    pub pen_r: i32,
}

impl Layout {
    /// Pixel of a point given in 1/16 glyph units.
    pub fn px(&self, x16: i32, y16: i32) -> (i32, i32) {
        let x = self.ox + x16 * self.s / 4096;
        let y = self.base - y16 * self.s / 4096;
        ((x + 128) >> 8, (y + 128) >> 8)
    }
}

/// Horizontal extent (1/16 glyph units) of the pen points spaced one unit apart.
fn extent16(line: &Line, slant: u8) -> (i32, i32) {
    let (mut lo, mut hi) = (i32::MAX, i32::MIN);
    for ev in Animator::new(line, slant, 16) {
        if let Pen::Down { x, .. } | Pen::To { x, .. } = ev {
            lo = lo.min(x);
            hi = hi.max(x);
        }
    }
    if lo > hi {
        (0, 0)
    } else {
        (lo, hi)
    }
}

pub fn layout(line: &Line, slant: u8) -> Layout {
    let (lo, hi) = extent16(line, slant);
    let band = (Y_MAX - Y_MIN) as i32; // 256 units
    let area_h = FOOT - HEAD; // 252 px
    let s_h = (area_h << 16) / (band + 12);
    let ext = (hi - lo).max(16);
    let s_w = (W - 20) * 16 * 65536 / ext;
    let s = s_h.min(s_w);
    let base = HEAD * 256 + (area_h * 256 - band * s / 256) / 2 + Y_MAX as i32 * s / 256;
    let ox = (W * 256 - (hi - lo) * s / 4096) / 2 - lo * s / 4096;
    let pen_r = ((5 * s + 65536) / 131072).clamp(1, 2);
    let step16 = (64 * 65536 + s) / (2 * s);
    Layout { ox, base, s, step16, pen_r }
}
