//! 15° slant of the pre-1975 Southern hand, integer only. The firmware uses the same formula:
//! `x + (int32_t)y * 27 / 100` (C and Rust both truncate toward zero).

use crate::path::P;

/// tan 15° ≈ 0.2679 ≈ 27 / 100.
pub const SLANT_NUM: i32 = 27;
pub const SLANT_DEN: i32 = 100;

pub fn slant_x(x: i16, y: i16, slant_deg: u8) -> i16 {
    if slant_deg != 0 {
        (x as i32 + (y as i32 * SLANT_NUM) / SLANT_DEN) as i16
    } else {
        x
    }
}

/// Glyph point → line point: offset by the item position, then slant.
pub fn place(p: P, dx: i16, dy: i16, slant_deg: u8) -> P {
    let (x, y) = (p.x + dx, p.y + dy);
    P::new(slant_x(x, y, slant_deg), y)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn slant_matches_c_truncation() {
        assert_eq!(slant_x(10, 0, 15), 10);
        assert_eq!(slant_x(10, 100, 15), 37);
        assert_eq!(slant_x(10, 160, 15), 53); // 4320 / 100 = 43
        assert_eq!(slant_x(10, -96, 15), -15); // -2592 / 100 = -25 (toward zero)
        assert_eq!(slant_x(10, -96, 0), 10);
    }
}
