//! Vietnamese text → glyph placements on one ô ly line.
//!
//! Each character is decomposed into base letter + letter mark (hat, breve, horn, bar) + tone, both
//! from precomposed (NFC) and from combining (NFD) input. Placement order follows how a child writes
//! a word: all letter bodies of the word left to right, then its marks, then its tones; then the
//! next word. Uppercase decomposes like lowercase and is drawn with the lowercase glyph
//! (`Letter::upper` tells the caller; there are no capital glyphs yet).

use crate::glyphs::{self, Glyph, Kind, Mark, Tone};

/// One decomposed character.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Letter {
    /// ASCII base: a-z or 0-9.
    pub base: u8,
    pub mark: Option<Mark>,
    pub tone: Tone,
    pub upper: bool,
}

impl Letter {
    const fn new(base: u8) -> Self {
        Letter { base, mark: None, tone: Tone::None, upper: false }
    }
}

/// Precomposed vowels: row = (base, mark), columns = tones in `Tone::ALL` order
/// (none, huyền, sắc, hỏi, ngã, nặng). Lowercase rows first, uppercase rows after.
const VOWELS: [(u8, Option<Mark>, &str); 24] = [
    (b'a', None, "aàáảãạ"),
    (b'a', Some(Mark::Breve), "ăằắẳẵặ"),
    (b'a', Some(Mark::Hat), "âầấẩẫậ"),
    (b'e', None, "eèéẻẽẹ"),
    (b'e', Some(Mark::Hat), "êềếểễệ"),
    (b'i', None, "iìíỉĩị"),
    (b'o', None, "oòóỏõọ"),
    (b'o', Some(Mark::Hat), "ôồốổỗộ"),
    (b'o', Some(Mark::Horn), "ơờớởỡợ"),
    (b'u', None, "uùúủũụ"),
    (b'u', Some(Mark::Horn), "ưừứửữự"),
    (b'y', None, "yỳýỷỹỵ"),
    (b'a', None, "AÀÁẢÃẠ"),
    (b'a', Some(Mark::Breve), "ĂẰẮẲẴẶ"),
    (b'a', Some(Mark::Hat), "ÂẦẤẨẪẬ"),
    (b'e', None, "EÈÉẺẼẸ"),
    (b'e', Some(Mark::Hat), "ÊỀẾỂỄỆ"),
    (b'i', None, "IÌÍỈĨỊ"),
    (b'o', None, "OÒÓỎÕỌ"),
    (b'o', Some(Mark::Hat), "ÔỒỐỔỖỘ"),
    (b'o', Some(Mark::Horn), "ƠỜỚỞỠỢ"),
    (b'u', None, "UÙÚỦŨỤ"),
    (b'u', Some(Mark::Horn), "ƯỪỨỬỮỰ"),
    (b'y', None, "YỲÝỶỸỴ"),
];

/// The letters of Vietnamese (29) in alphabet order, for sheets and tests.
pub const ALPHABET: [&str; 29] = [
    "a", "ă", "â", "b", "c", "d", "đ", "e", "ê", "g", "h", "i", "k", "l", "m", "n", "o", "ô", "ơ", "p", "q", "r",
    "s", "t", "u", "ư", "v", "x", "y",
];

/// Decompose one precomposed character. Combining marks (NFD) are handled by `letters()`.
pub fn decompose(c: char) -> Option<Letter> {
    match c {
        'a'..='z' if !matches!(c, 'f' | 'j' | 'w' | 'z') => return Some(Letter::new(c as u8)),
        'A'..='Z' if !matches!(c, 'F' | 'J' | 'W' | 'Z') => {
            return Some(Letter { upper: true, ..Letter::new(c.to_ascii_lowercase() as u8) })
        }
        '0'..='9' => return Some(Letter::new(c as u8)),
        'đ' => return Some(Letter { mark: Some(Mark::Bar), ..Letter::new(b'd') }),
        'Đ' => return Some(Letter { mark: Some(Mark::Bar), upper: true, ..Letter::new(b'd') }),
        _ => {}
    }
    for (row, (base, mark, chars)) in VOWELS.iter().enumerate() {
        if let Some(i) = chars.chars().position(|v| v == c) {
            return Some(Letter { base: *base, mark: *mark, tone: Tone::ALL[i], upper: row >= 12 });
        }
    }
    None
}

/// Combining marks used by Vietnamese NFD text.
fn combining(c: char) -> Option<Result<Mark, Tone>> {
    Some(match c {
        '\u{0300}' => Err(Tone::Huyen),
        '\u{0301}' => Err(Tone::Sac),
        '\u{0309}' => Err(Tone::Hoi),
        '\u{0303}' => Err(Tone::Nga),
        '\u{0323}' => Err(Tone::Nang),
        '\u{0302}' => Ok(Mark::Hat),
        '\u{0306}' => Ok(Mark::Breve),
        '\u{031B}' => Ok(Mark::Horn),
        _ => return None,
    })
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ComposeError {
    /// Character not in Vietnamese (byte offset in the input).
    Unsupported(usize),
    /// A combining mark that does not fit the letter before it.
    BadMark(usize),
    TooLong,
    Empty,
}

/// Iterates the input as letters (`None` = space between words).
pub fn letters(text: &str) -> impl Iterator<Item = Result<Option<Letter>, ComposeError>> + '_ {
    let mut it = text.char_indices().peekable();
    core::iter::from_fn(move || {
        let (at, c) = it.next()?;
        if c == ' ' {
            return Some(Ok(None));
        }
        let Some(mut l) = decompose(c) else {
            return Some(Err(if combining(c).is_some() { ComposeError::BadMark(at) } else { ComposeError::Unsupported(at) }));
        };
        while let Some(&(mat, mc)) = it.peek() {
            let Some(m) = combining(mc) else { break };
            it.next();
            match m {
                Err(t) if l.tone == Tone::None && is_vowel(l) => l.tone = t,
                Ok(Mark::Hat) if l.mark.is_none() && matches!(l.base, b'a' | b'e' | b'o') => l.mark = Some(Mark::Hat),
                Ok(Mark::Breve) if l.mark.is_none() && l.base == b'a' => l.mark = Some(Mark::Breve),
                Ok(Mark::Horn) if l.mark.is_none() && matches!(l.base, b'o' | b'u') => l.mark = Some(Mark::Horn),
                _ => return Some(Err(ComposeError::BadMark(mat))),
            }
        }
        Some(Ok(Some(l)))
    })
}

pub fn is_vowel(l: Letter) -> bool {
    matches!(l.base, b'a' | b'e' | b'i' | b'o' | b'u' | b'y')
}

/// One glyph placed on the line (glyph units, before slant).
#[derive(Clone, Copy, Debug)]
pub struct Item {
    pub glyph: &'static Glyph,
    pub x: i16,
    pub y: i16,
    /// Index of the letter (in the whole text, spaces not counted) this item belongs to.
    pub letter: u8,
}

pub const MAX_ITEMS: usize = 48;
pub const MAX_LETTERS: usize = 16;
/// Gap between words.
pub const SPACE: i16 = 40;
/// Height of a hat / breve; a tone over one sits this much higher.
pub const MARK_RISE: i16 = 17;
/// Where a nặng dot goes, below the baseline.
pub const NANG_Y: i16 = -16;

/// A composed line. Fixed capacity, no allocation.
#[derive(Clone, Debug)]
pub struct Line {
    items: [Option<Item>; MAX_ITEMS],
    len: usize,
    /// Total width (sum of advances and spaces).
    pub width: i16,
    pub letters: u8,
    /// Some letter was uppercase and is drawn as lowercase.
    pub had_upper: bool,
}

impl Line {
    pub fn items(&self) -> impl Iterator<Item = &Item> + Clone {
        self.items[..self.len].iter().flatten()
    }
    pub fn len(&self) -> usize {
        self.len
    }
    pub fn is_empty(&self) -> bool {
        self.len == 0
    }
    fn push(&mut self, it: Item) -> Result<(), ComposeError> {
        if self.len == MAX_ITEMS {
            return Err(ComposeError::TooLong);
        }
        self.items[self.len] = Some(it);
        self.len += 1;
        Ok(())
    }
}

/// Lay out a word / phrase / single glyph on one line starting at x = 0.
/// Names of basic strokes and tones ("S07", "T_HUYEN") give that glyph alone.
pub fn compose(text: &str) -> Result<Line, ComposeError> {
    let mut line = Line { items: [None; MAX_ITEMS], len: 0, width: 0, letters: 0, had_upper: false };
    if let Some(g) = glyphs::by_name(text).filter(|g| matches!(g.kind, Kind::Stroke | Kind::Tone)) {
        let y = if g.kind == Kind::Tone { 26 } else { 0 };
        let x = if g.kind == Kind::Tone { 24 } else { 0 };
        line.push(Item { glyph: g, x, y, letter: 0 })?;
        line.width = if g.kind == Kind::Tone { 48 } else { g.advance };
        line.letters = 1;
        return Ok(line);
    }
    // word buffer: letters of the current word and their x
    let mut word: [(Letter, i16); MAX_LETTERS] = [(Letter::new(b'a'), 0); MAX_LETTERS];
    let mut wn = 0usize;
    let mut x: i16 = 0;
    let mut first = 0u8; // letter index of word[0]
    let mut pending_space = false;
    let flush = |line: &mut Line, word: &[(Letter, i16)], first: u8| -> Result<(), ComposeError> {
        for (i, (l, lx)) in word.iter().enumerate() {
            let g = glyphs::by_char(l.base as char).ok_or(ComposeError::Unsupported(0))?;
            line.push(Item { glyph: g, x: *lx, y: 0, letter: first + i as u8 })?;
        }
        for (i, (l, lx)) in word.iter().enumerate() {
            let g = glyphs::by_char(l.base as char).ok_or(ComposeError::Unsupported(0))?;
            let at = match l.mark {
                Some(Mark::Hat) | Some(Mark::Breve) => Some(g.accent),
                Some(Mark::Horn) | Some(Mark::Bar) => Some(g.aux),
                Some(Mark::Dot) => None,
                // i keeps its dot unless a tone above replaces it (ị keeps it)
                None if l.base == b'i' && matches!(l.tone, Tone::None | Tone::Nang) => Some(g.aux),
                None => None,
            };
            if let Some(a) = at {
                let m = l.mark.unwrap_or(Mark::Dot);
                line.push(Item { glyph: glyphs::mark(m), x: lx + a.x, y: a.y, letter: first + i as u8 })?;
            }
        }
        for (i, (l, lx)) in word.iter().enumerate() {
            let Some(t) = glyphs::tone(l.tone) else { continue };
            let g = glyphs::by_char(l.base as char).ok_or(ComposeError::Unsupported(0))?;
            let (tx, ty) = match l.tone {
                // under y the dot goes below the first stem, clear of the descender loop
                Tone::Nang if l.base == b'y' => (14, NANG_Y),
                Tone::Nang => (g.accent.x, NANG_Y),
                _ if matches!(l.mark, Some(Mark::Hat) | Some(Mark::Breve)) => (g.accent.x, g.accent.y + MARK_RISE),
                _ => (g.accent.x, g.accent.y),
            };
            line.push(Item { glyph: t, x: lx + tx, y: ty, letter: first + i as u8 })?;
        }
        Ok(())
    };
    for r in letters(text) {
        match r? {
            None => {
                if wn > 0 {
                    flush(&mut line, &word[..wn], first)?;
                    first += wn as u8;
                    wn = 0;
                    pending_space = true;
                }
            }
            Some(l) => {
                if line.letters as usize >= MAX_LETTERS {
                    return Err(ComposeError::TooLong);
                }
                if pending_space {
                    x += SPACE;
                    pending_space = false;
                }
                let g = glyphs::by_char(l.base as char).ok_or(ComposeError::Unsupported(0))?;
                word[wn] = (l, x);
                wn += 1;
                x += g.advance;
                line.letters += 1;
                line.had_upper |= l.upper;
            }
        }
    }
    if wn > 0 {
        flush(&mut line, &word[..wn], first)?;
    }
    if line.letters == 0 {
        return Err(ComposeError::Empty);
    }
    line.width = x;
    Ok(line)
}

/// The precomposed character for a letter (NFC), e.g. (o, horn, sắc) → 'ớ'.
pub fn to_char(l: Letter) -> char {
    if !is_vowel(l) {
        let c = if l.mark == Some(Mark::Bar) { 'đ' } else { l.base as char };
        return if l.upper { if c == 'đ' { 'Đ' } else { c.to_ascii_uppercase() } } else { c };
    }
    let col = Tone::ALL.iter().position(|t| *t == l.tone).unwrap_or(0);
    VOWELS
        .iter()
        .enumerate()
        .find(|(row, (b, m, _))| *b == l.base && *m == l.mark && (*row >= 12) == l.upper)
        .and_then(|(_, (_, _, chars))| chars.chars().nth(col))
        .unwrap_or('?')
}
