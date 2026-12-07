//! Stroke data on the ô ly grid: 13 basic strokes, 22 base letters (the 7 others of the 29 are
//! composed: ă â ê ô ơ ư đ), digits 0–9, letter marks and the 5 tones.
//!
//! Units: 1 ô ly = 32; y = 0 on đường kẻ 1 (baseline), y up. Body letters are 2 ô ly tall (y 0..64),
//! t 3 ô ly (96), d đ 4 (128), b h k l 5 (160), p q reach -64, g y reach -96.
//! Each stroke is a path (see `path`), drawn in the order listed, in the direction it is written.
//! Marks and tones are drawn relative to an anchor (their (0, 0)), which the letter provides.

use crate::path::P;

/// Role of a glyph (and colour of its strokes when drawn: body strokes take the ink of their
/// stroke number, marks and tones take the diacritic ink).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Kind {
    Stroke = 0, // one of the 13 basic strokes (lesson S01..S13)
    Letter = 1,
    Digit = 2,
    Mark = 3, // letter marks: hat (â ê ô), breve (ă), horn (ơ ư), bar (đ), dot (i)
    Tone = 4,
}

#[derive(Clone, Copy, Debug)]
pub struct Glyph {
    /// ASCII for letters and digits; 0x0100 + n for stroke Sn; 0x0200 + n marks; 0x0300 + n tones.
    pub code: u16,
    pub name: &'static str,
    pub kind: Kind,
    /// Horizontal advance (letter width + spacing).
    pub advance: i16,
    /// Anchor for a hat / breve / tone above the letter (bottom centre of the mark).
    pub accent: P,
    /// Anchor for the letter's own extra mark: horn (o, u), bar (d), dot (i).
    pub aux: P,
    pub strokes: &'static [&'static str],
}

const fn g(
    code: u16,
    name: &'static str,
    kind: Kind,
    advance: i16,
    accent: (i16, i16),
    aux: (i16, i16),
    strokes: &'static [&'static str],
) -> Glyph {
    Glyph { code, name, kind, advance, accent: P::new(accent.0, accent.1), aux: P::new(aux.0, aux.1), strokes }
}

pub const CODE_STROKE: u16 = 0x0100;
pub const CODE_MARK: u16 = 0x0200;
pub const CODE_TONE: u16 = 0x0300;

/// Letter marks, in `Mark` order.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Mark {
    Hat = 1,
    Breve = 2,
    Horn = 3,
    Bar = 4,
    Dot = 5,
}

/// The 5 tones (none = 0).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Tone {
    None = 0,
    Huyen = 1, // `
    Sac = 2,   // ´
    Hoi = 3,   // ̉
    Nga = 4,   // ~
    Nang = 5,  // .
}

impl Tone {
    pub const ALL: [Tone; 6] = [Tone::None, Tone::Huyen, Tone::Sac, Tone::Hoi, Tone::Nga, Tone::Nang];
    pub fn name(self) -> &'static str {
        match self {
            Tone::None => "ngang",
            Tone::Huyen => "huyền",
            Tone::Sac => "sắc",
            Tone::Hoi => "hỏi",
            Tone::Nga => "ngã",
            Tone::Nang => "nặng",
        }
    }
}

/// All glyphs. Order is the data order emitted for the firmware.
pub static GLYPHS: &[Glyph] = &[
    // ---- 13 basic strokes (Lớp Đồng Ấu) -------------------------------------------------------
    g(0x101, "S01", Kind::Stroke, 40, (20, 74), (0, 0), &["M 20 64 L 20 0"]),
    g(0x102, "S02", Kind::Stroke, 60, (30, 74), (0, 0), &["M 4 32 L 52 32"]),
    g(0x103, "S03", Kind::Stroke, 48, (24, 74), (0, 0), &["M 40 64 L 6 0"]),
    g(0x104, "S04", Kind::Stroke, 48, (24, 74), (0, 0), &["M 6 64 L 40 0"]),
    g(0x105, "S05", Kind::Stroke, 50, (24, 74), (0, 0), &["E 24 32 20 32 40 320"]),
    g(0x106, "S06", Kind::Stroke, 50, (24, 74), (0, 0), &["E 22 32 20 32 140 -140"]),
    g(0x107, "S07", Kind::Stroke, 52, (24, 74), (0, 0), &["E 24 32 21 32 45 405"]),
    g(0x108, "S08", Kind::Stroke, 44, (20, 74), (0, 0), &["M 4 36 Q 8 64 20 64 Q 32 64 32 50 L 32 0"]),
    g(0x109, "S09", Kind::Stroke, 44, (20, 74), (0, 0), &["M 10 64 L 10 16 Q 10 0 22 0 Q 31 0 34 30"]),
    g(
        0x10A,
        "S10",
        Kind::Stroke,
        60,
        (28, 74),
        (0, 0),
        &["M 4 36 Q 8 64 20 64 Q 32 64 32 50 L 32 16 Q 32 0 44 0 Q 53 0 56 30"],
    ),
    g(
        0x10B,
        "S11",
        Kind::Stroke,
        44,
        (20, 74),
        (0, 0),
        &["M 4 32 Q 34 60 34 124 Q 34 160 23 160 Q 14 160 14 128 L 14 0"],
    ),
    g(
        0x10C,
        "S12",
        Kind::Stroke,
        48,
        (24, 74),
        (0, 0),
        &["M 30 64 L 30 -64 Q 30 -96 19 -96 Q 8 -96 8 -64 Q 8 -10 46 30"],
    ),
    g(0x10D, "S13", Kind::Stroke, 52, (24, 74), (0, 0), &["M 4 30 Q 14 64 28 64 Q 38 64 34 54 Q 30 44 22 48 Q 16 54 28 54 L 48 52"]),
    // ---- letters (body 0..64) ------------------------------------------------------------------
    g(
        b'a' as u16,
        "a",
        Kind::Letter,
        66,
        (22, 74),
        (0, 0),
        &["E 22 32 19 32 45 405", "M 42 64 L 42 16 Q 42 0 52 0 Q 60 0 63 30"],
    ),
    g(
        b'b' as u16,
        "b",
        Kind::Letter,
        58,
        (24, 74),
        (0, 0),
        &["M 2 32 Q 32 60 32 124 Q 32 160 22 160 Q 12 160 12 128 L 12 16 Q 12 0 28 0 Q 44 0 44 36 Q 44 60 36 62 Q 28 64 30 54 Q 32 48 54 52"],
    ),
    g(b'c' as u16, "c", Kind::Letter, 48, (24, 74), (0, 0), &["E 24 32 20 32 40 320"]),
    g(
        b'd' as u16,
        "d",
        Kind::Letter,
        66,
        (22, 74),
        (42, 100),
        &["E 22 32 19 32 45 405", "M 42 128 L 42 16 Q 42 0 52 0 Q 60 0 63 30"],
    ),
    g(
        b'e' as u16,
        "e",
        Kind::Letter,
        50,
        (22, 74),
        (0, 0),
        &["M 4 26 Q 38 26 38 46 Q 38 64 22 64 Q 4 64 4 32 Q 4 0 24 0 Q 36 0 42 14"],
    ),
    g(
        b'g' as u16,
        "g",
        Kind::Letter,
        66,
        (22, 74),
        (0, 0),
        &["E 22 32 19 32 45 405", "M 42 64 L 42 -64 Q 42 -96 30 -96 Q 20 -96 20 -64 Q 20 -16 60 26"],
    ),
    g(
        b'h' as u16,
        "h",
        Kind::Letter,
        68,
        (36, 74),
        (0, 0),
        &[
            "M 2 32 Q 32 60 32 124 Q 32 160 22 160 Q 12 160 12 128 L 12 0",
            "M 12 34 Q 20 64 34 64 Q 44 64 44 50 L 44 16 Q 44 0 54 0 Q 62 0 65 30",
        ],
    ),
    g(b'i' as u16, "i", Kind::Letter, 40, (14, 74), (14, 86), &["M 2 36 L 14 64 L 14 16 Q 14 0 24 0 Q 32 0 35 30"]),
    g(
        b'k' as u16,
        "k",
        Kind::Letter,
        68,
        (36, 74),
        (0, 0),
        &[
            "M 2 32 Q 32 60 32 124 Q 32 160 22 160 Q 12 160 12 128 L 12 0",
            "M 12 30 Q 24 62 38 62 Q 50 60 46 48 Q 42 36 26 36 Q 42 34 44 16 Q 46 0 56 0 Q 63 0 66 30",
        ],
    ),
    g(
        b'l' as u16,
        "l",
        Kind::Letter,
        40,
        (22, 74),
        (0, 0),
        &["M 2 32 Q 32 60 32 124 Q 32 160 22 160 Q 12 160 12 128 L 12 16 Q 12 0 24 0 Q 32 0 35 30"],
    ),
    g(
        b'm' as u16,
        "m",
        Kind::Letter,
        98,
        (48, 74),
        (0, 0),
        &[
            "M 2 36 Q 6 64 15 64 Q 22 64 22 52 L 22 0",
            "M 22 36 Q 30 64 39 64 Q 48 64 48 52 L 48 0",
            "M 48 36 Q 56 64 66 64 Q 74 64 74 50 L 74 16 Q 74 0 84 0 Q 92 0 95 30",
        ],
    ),
    g(
        b'n' as u16,
        "n",
        Kind::Letter,
        72,
        (36, 74),
        (0, 0),
        &["M 2 36 Q 6 64 15 64 Q 22 64 22 52 L 22 0", "M 22 36 Q 30 64 40 64 Q 48 64 48 50 L 48 16 Q 48 0 58 0 Q 66 0 69 30"],
    ),
    g(b'o' as u16, "o", Kind::Letter, 52, (24, 74), (42, 54), &["E 24 32 21 32 45 405"]),
    g(
        b'p' as u16,
        "p",
        Kind::Letter,
        70,
        (36, 74),
        (0, 0),
        &["M 2 36 L 14 64 L 14 -64", "M 14 36 Q 22 64 34 64 Q 46 64 46 50 L 46 16 Q 46 0 56 0 Q 64 0 67 30"],
    ),
    g(b'q' as u16, "q", Kind::Letter, 52, (22, 74), (0, 0), &["E 22 32 19 32 45 405", "M 42 64 L 42 -64"]),
    g(
        b'r' as u16,
        "r",
        Kind::Letter,
        60,
        (30, 74),
        (0, 0),
        &["M 2 32 L 17 72 Q 16 58 9 60 Q 3 63 10 66 Q 18 69 28 66 Q 38 62 38 50 L 38 16 Q 38 0 48 0 Q 56 0 59 30"],
    ),
    g(b's' as u16, "s", Kind::Letter, 44, (20, 74), (0, 0), &["M 2 32 L 18 72 Q 36 50 34 26 Q 32 0 17 0 Q 4 0 4 10 Q 4 20 17 20"]),
    g(
        b't' as u16,
        "t",
        Kind::Letter,
        42,
        (16, 74),
        (0, 0),
        &["M 2 40 L 16 96 L 16 16 Q 16 0 26 0 Q 34 0 37 30", "M 3 64 L 31 64"],
    ),
    g(
        b'u' as u16,
        "u",
        Kind::Letter,
        68,
        (30, 74),
        (44, 60),
        &["M 2 36 L 14 64 L 14 16 Q 14 0 28 0 Q 40 0 44 30", "M 44 64 L 44 16 Q 44 0 54 0 Q 62 0 65 30"],
    ),
    g(
        b'v' as u16,
        "v",
        Kind::Letter,
        60,
        (30, 74),
        (0, 0),
        &["M 2 36 Q 6 64 15 64 Q 23 64 23 50 L 23 26 Q 23 0 35 0 Q 46 0 46 36 Q 46 60 39 62 Q 32 64 34 55 Q 36 49 56 52"],
    ),
    g(
        b'x' as u16,
        "x",
        Kind::Letter,
        60,
        (28, 74),
        (0, 0),
        &[
            "M 5 56 Q 12 66 20 60 Q 28 52 28 32 Q 28 8 18 3 Q 10 0 4 8",
            "M 51 56 Q 44 66 36 60 Q 28 52 28 32 Q 28 8 38 3 Q 46 0 52 8",
        ],
    ),
    g(
        b'y' as u16,
        "y",
        Kind::Letter,
        68,
        (30, 74),
        (0, 0),
        &[
            "M 2 36 L 14 64 L 14 16 Q 14 0 28 0 Q 40 0 44 30",
            "M 44 64 L 44 -64 Q 44 -96 32 -96 Q 22 -96 22 -64 Q 22 -16 62 26",
        ],
    ),
    // ---- digits (2 ô ly tall, ~1 ô ly wide) ---------------------------------------------------
    g(b'0' as u16, "0", Kind::Digit, 46, (20, 74), (0, 0), &["E 20 32 17 32 90 450"]),
    g(b'1' as u16, "1", Kind::Digit, 46, (20, 74), (0, 0), &["M 6 42 L 28 64 L 28 0"]),
    g(b'2' as u16, "2", Kind::Digit, 46, (20, 74), (0, 0), &["M 4 48 Q 6 64 20 64 Q 35 64 35 48 Q 35 34 20 22 L 3 0 L 38 0"]),
    g(
        b'3' as u16,
        "3",
        Kind::Digit,
        46,
        (20, 74),
        (0, 0),
        &["M 5 54 Q 11 64 20 64 Q 34 64 34 50 Q 34 36 18 36 Q 36 36 36 18 Q 36 0 18 0 Q 6 0 2 10"],
    ),
    g(b'4' as u16, "4", Kind::Digit, 46, (20, 74), (0, 0), &["M 24 64 L 2 20 L 38 20", "M 28 40 L 28 0"]),
    g(
        b'5' as u16,
        "5",
        Kind::Digit,
        46,
        (20, 74),
        (0, 0),
        &["M 9 64 L 6 36 Q 13 40 20 40 Q 36 40 36 20 Q 36 0 18 0 Q 6 0 2 10", "M 9 64 L 34 64"],
    ),
    g(
        b'6' as u16,
        "6",
        Kind::Digit,
        46,
        (20, 74),
        (0, 0),
        &["M 32 60 Q 26 64 19 64 Q 3 64 3 30 Q 3 0 19 0 Q 35 0 35 20 Q 35 40 19 40 Q 5 40 3 26"],
    ),
    g(b'7' as u16, "7", Kind::Digit, 46, (20, 74), (0, 0), &["M 3 64 L 37 64 L 12 0"]),
    g(
        b'8' as u16,
        "8",
        Kind::Digit,
        46,
        (20, 74),
        (0, 0),
        &["M 33 54 Q 30 64 19 64 Q 5 64 5 50 Q 5 38 19 34 Q 35 30 35 16 Q 35 0 19 0 Q 3 0 3 16 Q 3 30 19 34 Q 33 38 33 50 L 33 54"],
    ),
    g(
        b'9' as u16,
        "9",
        Kind::Digit,
        46,
        (20, 74),
        (0, 0),
        &["E 19 46 15 18 20 380", "M 33 52 Q 35 30 32 14 Q 29 0 16 0 Q 7 0 3 7"],
    ),
    // ---- marks (anchor = (0, 0)) ----------------------------------------------------------------
    g(CODE_MARK + 1, "hat", Kind::Mark, 0, (0, 0), (0, 0), &["M -10 0 L 0 12 L 10 0"]),
    g(CODE_MARK + 2, "breve", Kind::Mark, 0, (0, 0), (0, 0), &["M -10 12 Q 0 -6 10 12"]),
    g(CODE_MARK + 3, "horn", Kind::Mark, 0, (0, 0), (0, 0), &["M 0 0 Q 9 1 12 12"]),
    g(CODE_MARK + 4, "bar", Kind::Mark, 0, (0, 0), (0, 0), &["M -12 0 L 12 0"]),
    g(CODE_MARK + 5, "dot", Kind::Mark, 0, (0, 0), (0, 0), &["E 0 3 3 3 90 450"]),
    // ---- tones (anchor = bottom centre; nặng: top centre, below the letter) --------------------
    g(CODE_TONE + 1, "T_HUYEN", Kind::Tone, 0, (0, 0), (0, 0), &["M -6 14 L 4 0"]),
    g(CODE_TONE + 2, "T_SAC", Kind::Tone, 0, (0, 0), (0, 0), &["M 6 14 L -4 0"]),
    g(CODE_TONE + 3, "T_HOI", Kind::Tone, 0, (0, 0), (0, 0), &["M -5 12 Q -2 18 4 16 Q 8 12 4 8 Q 0 6 0 0"]),
    g(CODE_TONE + 4, "T_NGA", Kind::Tone, 0, (0, 0), (0, 0), &["M -10 3 Q -6 12 -1 7 Q 4 2 10 11"]),
    g(CODE_TONE + 5, "T_NANG", Kind::Tone, 0, (0, 0), (0, 0), &["E 0 -3 3 3 90 450"]),
];

pub fn by_code(code: u16) -> Option<&'static Glyph> {
    GLYPHS.iter().find(|g| g.code == code)
}

pub fn by_name(name: &str) -> Option<&'static Glyph> {
    GLYPHS.iter().find(|g| g.name == name)
}

/// Glyph for an ASCII letter (lowercase) or digit.
pub fn by_char(c: char) -> Option<&'static Glyph> {
    if c.is_ascii_lowercase() || c.is_ascii_digit() {
        by_code(c as u16).filter(|g| matches!(g.kind, Kind::Letter | Kind::Digit))
    } else {
        None
    }
}

pub fn mark(m: Mark) -> &'static Glyph {
    // every Mark has a glyph (tested)
    by_code(CODE_MARK + m as u16).unwrap_or(&GLYPHS[0])
}

pub fn tone(t: Tone) -> Option<&'static Glyph> {
    if t == Tone::None {
        None
    } else {
        by_code(CODE_TONE + t as u16)
    }
}
