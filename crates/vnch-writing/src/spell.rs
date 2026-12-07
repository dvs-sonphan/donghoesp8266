//! Spelling aloud (đánh vần) for the web page's voice (Web Speech API, vi-VN on the phone).
//!
//! Two historic styles:
//! - `Post1956` (default, Bộ Quốc gia Giáo dục): consonants by sound — "bờ, a, ba";
//!   "cờ, a, ca, sắc, cá".
//! - `Pre1956`: consonants by their (French-derived) letter names — "bê, a, ba";
//!   "em, e, me, nặng, mẹ".
//!
//! Each syllable: onset, rhyme, toneless syllable, then tone name and the full syllable.
//! Syllables are separated by "; ". A text that is only an onset (a consonant or digraph lesson)
//! or a single vowel gives just its name.

use core::fmt::{self, Write};

use crate::compose::{letters, to_char, Letter};
use crate::glyphs::{Mark, Tone};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Style {
    Post1956,
    Pre1956,
}

/// Onsets, longest first, as base-letter strings ('D' stands for đ).
const ONSETS: [(&str, &str, &str); 28] = [
    // (letters, post-1956 sound, pre-1956 letter names)
    ("ngh", "ngờ kép", "en giê hát"),
    ("ng", "ngờ", "en giê"),
    ("nh", "nhờ", "en hát"),
    ("ch", "chờ", "xê hát"),
    ("gh", "gờ kép", "giê hát"),
    ("gi", "giờ", "giê i"),
    ("kh", "khờ", "ca hát"),
    ("ph", "phờ", "pê hát"),
    ("qu", "quờ", "cu u"),
    ("th", "thờ", "tê hát"),
    ("tr", "trờ", "tê e-rờ"),
    ("b", "bờ", "bê"),
    ("c", "cờ", "xê"),
    ("d", "dờ", "dê"),
    ("D", "đờ", "đê"),
    ("g", "gờ", "giê"),
    ("h", "hờ", "hát"),
    ("k", "ca", "ca"),
    ("l", "lờ", "e-lờ"),
    ("m", "mờ", "em"),
    ("n", "nờ", "en"),
    ("p", "pờ", "pê"),
    ("q", "quờ", "cu"),
    ("r", "rờ", "e-rờ"),
    ("s", "sờ", "ét-xì"),
    ("t", "tờ", "tê"),
    ("v", "vờ", "vê"),
    ("x", "xờ", "ích-xì"),
];

fn key(l: &Letter) -> u8 {
    if l.mark == Some(Mark::Bar) {
        b'D'
    } else {
        l.base
    }
}

/// Spoken name of a single vowel letter.
fn vowel_name(l: Letter, style: Style) -> &'static str {
    match (l.base, l.mark) {
        (b'a', Some(Mark::Breve)) => "á",
        (b'a', Some(Mark::Hat)) => "ớ",
        (b'y', _) if style == Style::Pre1956 => "i-cờ-rét",
        (b'y', _) => "i dài",
        _ => "",
    }
}

fn put_letters<W: Write>(out: &mut W, ls: &[Letter], toneless: bool) -> fmt::Result {
    for l in ls {
        let l = if toneless { Letter { tone: Tone::None, upper: false, ..*l } } else { Letter { upper: false, ..*l } };
        out.write_char(to_char(l))?;
    }
    Ok(())
}

fn syllable<W: Write>(out: &mut W, ls: &[Letter], style: Style) -> fmt::Result {
    // onset: longest prefix in ONSETS whose letters carry no tone (gì = g + ì)
    let mut onset: Option<&(&str, &str, &str)> = None;
    for o in ONSETS.iter() {
        let k = o.0.as_bytes();
        if k.len() <= ls.len() && k.iter().zip(ls).all(|(c, l)| *c == key(l) && l.tone == Tone::None) {
            onset = Some(o);
            break;
        }
    }
    let n = onset.map_or(0, |o| o.0.len());
    let rhyme = &ls[n..];
    let tone = ls.iter().map(|l| l.tone).find(|t| *t != Tone::None).unwrap_or(Tone::None);
    let name = |o: &(&str, &'static str, &'static str)| if style == Style::Post1956 { o.1 } else { o.2 };
    if rhyme.is_empty() {
        // consonant / digraph alone
        return out.write_str(onset.map_or("", name));
    }
    if n == 0 && rhyme.len() == 1 && tone == Tone::None {
        let v = vowel_name(rhyme[0], style);
        return if v.is_empty() { put_letters(out, rhyme, false) } else { out.write_str(v) };
    }
    if let Some(o) = onset {
        out.write_str(name(o))?;
        out.write_str(", ")?;
        put_letters(out, rhyme, true)?;
        out.write_str(", ")?;
    }
    put_letters(out, ls, true)?;
    if tone != Tone::None {
        out.write_str(", ")?;
        out.write_str(tone.name())?;
        out.write_str(", ")?;
        put_letters(out, ls, false)?;
    }
    Ok(())
}

/// Write the spelling of `text`. Unsupported characters are skipped.
pub fn spell<W: Write>(text: &str, style: Style, out: &mut W) -> fmt::Result {
    let mut buf = [Letter { base: b'a', mark: None, tone: Tone::None, upper: false }; 16];
    let mut n = 0usize;
    let mut first = true;
    let flush = |out: &mut W, buf: &[Letter], first: &mut bool| -> fmt::Result {
        if buf.is_empty() {
            return Ok(());
        }
        if !*first {
            out.write_str("; ")?;
        }
        *first = false;
        if buf.iter().any(|l| l.base.is_ascii_digit()) {
            return put_letters(out, buf, false); // digits are read as written
        }
        syllable(out, buf, style)
    };
    for r in letters(text) {
        match r {
            Ok(Some(l)) if n < buf.len() => {
                buf[n] = l;
                n += 1;
            }
            Ok(Some(_)) | Err(_) => {}
            Ok(None) => {
                flush(out, &buf[..n], &mut first)?;
                n = 0;
            }
        }
    }
    flush(out, &buf[..n], &mut first)
}
