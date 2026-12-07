//! M1 gate (docs/rust_migration_plan.md): coordinates in range, closed curves counter-clockwise,
//! every Vietnamese letter (134 non-ASCII + ASCII) decomposed and placed, course data valid.

use std::collections::HashSet;
use std::string::String;

use unicode_normalization::UnicodeNormalization;
use vnch_writing::animator::{Animator, Pen};
use vnch_writing::compose::{self, compose, decompose, letters, to_char, ComposeError, Letter};
use vnch_writing::curriculum::{self, LESSONS};
use vnch_writing::glyphs::{self, Kind, Mark, Tone, GLYPHS};
use vnch_writing::path::{flatten16, PathIter, Seg};
use vnch_writing::slant::place;
use vnch_writing::spell::{spell, Style};
use vnch_writing::{Y_MAX, Y_MIN};

/// Every point of every placed stroke (ends and controls) of a composed text.
fn placed_points(text: &str, slant: u8) -> Vec<(i16, i16)> {
    let line = compose(text).unwrap_or_else(|e| panic!("{text}: {e:?}"));
    let mut v = Vec::new();
    for it in line.items() {
        for s in it.glyph.strokes {
            for seg in PathIter::new(s) {
                let seg = seg.unwrap_or_else(|e| panic!("{text} {}: {e:?}", it.glyph.name));
                let pts: Vec<_> = match seg {
                    Seg::Move(p) | Seg::Line(p) => vec![p],
                    Seg::Quad(c, p) => vec![c, p],
                };
                for p in pts {
                    let q = place(p, it.x, it.y, slant);
                    v.push((q.x, q.y));
                }
            }
        }
    }
    v
}

/// The 134 non-ASCII Vietnamese letters: 12 vowels × 6 tones × 2 cases minus the 12 plain ASCII
/// vowels, plus đ / Đ.
fn all_non_ascii() -> Vec<char> {
    let mut v = Vec::new();
    for base in ["a", "ă", "â", "e", "ê", "i", "o", "ô", "ơ", "u", "ư", "y"] {
        for tone in ["", "\u{300}", "\u{301}", "\u{309}", "\u{303}", "\u{323}"] {
            for up in [false, true] {
                let s: String = if up { base.to_uppercase() } else { base.to_string() };
                let c: String = format!("{s}{tone}").nfc().collect();
                let ch = c.chars().next().expect("char");
                assert_eq!(c.chars().count(), 1, "{s}+{tone:?} has no precomposed form");
                if !ch.is_ascii() {
                    v.push(ch);
                }
            }
        }
    }
    v.push('đ');
    v.push('Đ');
    v
}

#[test]
fn glyph_paths_parse_and_start_with_pen_down() {
    let mut codes = HashSet::new();
    let mut names = HashSet::new();
    for g in GLYPHS {
        assert!(codes.insert(g.code), "duplicate code {:#x}", g.code);
        assert!(names.insert(g.name), "duplicate name {}", g.name);
        assert!(!g.strokes.is_empty(), "{}", g.name);
        for s in g.strokes {
            let segs: Vec<_> = PathIter::new(s).collect();
            assert!(matches!(segs.first(), Some(Ok(Seg::Move(_)))), "{} {s}: no pen down", g.name);
            assert!(segs.len() >= 2, "{} {s}: empty stroke", g.name);
            for r in &segs[1..] {
                match r {
                    Ok(Seg::Move(_)) => panic!("{}: second pen down inside a stroke", g.name),
                    Err(e) => panic!("{} {s}: {e:?}", g.name),
                    _ => {}
                }
            }
        }
    }
    // the inventory the spec asks for
    let count = |k| GLYPHS.iter().filter(|g| g.kind == k).count();
    assert_eq!(count(Kind::Stroke), 13);
    assert_eq!(count(Kind::Digit), 10);
    assert_eq!(count(Kind::Tone), 5);
    assert_eq!(count(Kind::Mark), 5);
    assert_eq!(count(Kind::Letter), 22); // + ă â đ ê ô ơ ư composed = 29
    for m in [Mark::Hat, Mark::Breve, Mark::Horn, Mark::Bar, Mark::Dot] {
        assert_eq!(glyphs::mark(m).code, glyphs::CODE_MARK + m as u16);
    }
}

#[test]
fn all_coordinates_within_the_grid() {
    let mut texts: Vec<String> = GLYPHS
        .iter()
        .filter(|g| matches!(g.kind, Kind::Stroke | Kind::Tone))
        .map(|g| g.name.to_string())
        .collect();
    texts.extend(compose::ALPHABET.iter().map(|s| s.to_string()));
    texts.extend((0..10).map(|d| d.to_string()));
    texts.extend(all_non_ascii().iter().map(|c| c.to_string()));
    texts.extend(LESSONS.iter().map(|l| l.text.to_string()));
    let mut n = 0;
    for t in &texts {
        for slant in [0, 15] {
            for (x, y) in placed_points(t, slant) {
                assert!((Y_MIN..=Y_MAX).contains(&y), "{t}: y {y} outside [{Y_MIN}, {Y_MAX}]");
                assert!(x > -40 && x < 1000, "{t}: x {x}");
                n += 1;
            }
        }
    }
    assert!(n > 5000, "{n}");
    // heights of the letters (ô ly): body 2, t 3, d 4, b h k l 5, p q -2, g y -3
    let span = |t: &str| {
        let p = placed_points(t, 0);
        (p.iter().map(|q| q.1).min().unwrap_or(0), p.iter().map(|q| q.1).max().unwrap_or(0))
    };
    for (t, lo, hi) in [("o", 0, 64), ("t", 0, 96), ("d", 0, 128), ("b", 0, 160), ("p", -64, 64), ("g", -96, 64)] {
        let (a, b) = span(t);
        assert!((a - lo).abs() <= 2 && (b - hi).abs() <= 8, "{t}: y {a}..{b}, want {lo}..{hi}");
    }
}

/// Signed area (y up) of a closed stroke; > 0 means counter-clockwise as the child sees it.
fn signed_area(path: &str) -> (i64, (i32, i32), (i32, i32)) {
    let mut pts = Vec::new();
    flatten16(path, 16, |x, y| pts.push((x as i64, y as i64))).expect("path");
    let mut a = 0i64;
    for w in pts.windows(2) {
        a += w[0].0 * w[1].1 - w[1].0 * w[0].1;
    }
    let (f, l) = (pts[0], pts[pts.len() - 1]);
    a += l.0 * f.1 - f.0 * l.1;
    (a / 2, (f.0 as i32, f.1 as i32), (l.0 as i32, l.1 as i32))
}

#[test]
fn closed_curves_are_counter_clockwise() {
    for t in ["S07", "o", "ô", "ơ", "a", "ă", "â", "d", "đ", "q", "g", "0"] {
        let line = compose(t).expect(t);
        let first = line.items().next().expect("item");
        let path = first.glyph.strokes[0];
        let (area, start, end) = signed_area(path);
        let gap = (start.0 - end.0).abs().max((start.1 - end.1).abs());
        assert!(gap <= 32, "{t}: closed curve not closed ({start:?} → {end:?})");
        assert!(area > 0, "{t}: area {area} — drawn clockwise");
        // starts on the right half, near the top (below đường kẻ 3) — except 0, which starts on top
        if t != "0" {
            assert!(start.1 > 40 * 16 && start.1 < 64 * 16, "{t}: starts at y {}", start.1 / 16);
        }
    }
}

#[test]
fn table_of_134_letters_matches_unicode() {
    let all = all_non_ascii();
    assert_eq!(all.len(), 134);
    let tone_of = |c: char| match c {
        '\u{300}' => Some(Tone::Huyen),
        '\u{301}' => Some(Tone::Sac),
        '\u{309}' => Some(Tone::Hoi),
        '\u{303}' => Some(Tone::Nga),
        '\u{323}' => Some(Tone::Nang),
        _ => None,
    };
    for &c in &all {
        let l = decompose(c).unwrap_or_else(|| panic!("{c} not decomposed"));
        // oracle: Unicode NFD
        let nfd: Vec<char> = std::iter::once(c).nfd().collect();
        if c == 'đ' || c == 'Đ' {
            assert_eq!((l.base, l.mark), (b'd', Some(Mark::Bar)));
        } else {
            assert_eq!(nfd[0].to_ascii_lowercase() as u8, l.base, "{c}");
            assert_eq!(nfd[0].is_uppercase(), l.upper, "{c}");
            let mark = nfd[1..].iter().find_map(|m| match m {
                '\u{302}' => Some(Mark::Hat),
                '\u{306}' => Some(Mark::Breve),
                '\u{31B}' => Some(Mark::Horn),
                _ => None,
            });
            assert_eq!(mark, l.mark, "{c}");
            assert_eq!(nfd[1..].iter().find_map(|m| tone_of(*m)).unwrap_or(Tone::None), l.tone, "{c}");
        }
        assert_eq!(to_char(l), c, "round trip");
        // NFD input decomposes the same way
        let s: String = std::iter::once(c).nfd().collect();
        let got: Vec<_> = letters(&s).collect();
        assert_eq!(got, vec![Ok(Some(l))], "{c} as NFD");
        // and composes: body, mark (if any), tone (if any), all placed where they belong
        let line = compose(&c.to_string()).unwrap_or_else(|e| panic!("{c}: {e:?}"));
        let items: Vec<_> = line.items().collect();
        let body = items[0].glyph;
        assert_eq!(body.code, l.base as u16);
        let has_dot = l.base == b'i' && matches!(l.tone, Tone::None | Tone::Nang);
        let want = 1 + l.mark.is_some() as usize + (l.tone != Tone::None) as usize + has_dot as usize;
        assert_eq!(items.len(), want, "{c}: {:?}", items.iter().map(|i| i.glyph.name).collect::<Vec<_>>());
        if let Some(t) = glyphs::tone(l.tone) {
            let ti = items.iter().find(|i| i.glyph.code == t.code).expect("tone item");
            let want_x = if l.base == b'y' && l.tone == Tone::Nang { 14 } else { body.accent.x };
            assert_eq!(ti.x, want_x, "{c}: tone centred on the vowel (ỵ: under the first stem)");
            if l.tone == Tone::Nang {
                assert!(ti.y < 0, "{c}: nặng below the baseline");
            } else if matches!(l.mark, Some(Mark::Hat) | Some(Mark::Breve)) {
                assert!(ti.y > body.accent.y + 12, "{c}: tone sits above the hat / breve");
            } else {
                assert!(ti.y >= 70, "{c}: tone above the letter");
            }
        }
        assert_eq!(line.had_upper, l.upper);
    }
    // the remaining ASCII letters of Vietnamese and digits
    for c in "abcdeghiklmnopqrstuvxy0123456789".chars() {
        assert!(compose(&c.to_string()).is_ok(), "{c}");
    }
}

#[test]
fn bad_input_is_an_error_not_a_panic() {
    assert_eq!(compose("f").err(), Some(ComposeError::Unsupported(0)));
    assert!(compose("").is_err());
    assert!(compose("   ").is_err());
    assert!(compose("\u{301}a").is_err(), "lone tone");
    assert!(compose("b\u{301}").is_err(), "tone on a consonant");
    assert!(compose("a\u{301}\u{300}").is_err(), "two tones");
    assert!(compose("abcdeghiklmnopqrs").is_err(), "17 letters");
    // pseudo-random strings from a mixed pool: never panic
    let pool: Vec<char> = "aăâbcdđeêghiklmnoôơpqrstuưvxy AĐÉ0123456789fwz!\u{301}\u{302}\u{31B}ỹ".chars().collect();
    let mut seed = 12345u32;
    for _ in 0..20000 {
        let mut s = String::new();
        seed = seed.wrapping_mul(1103515245).wrapping_add(12345);
        for _ in 0..(seed >> 16) % 20 {
            seed = seed.wrapping_mul(1103515245).wrapping_add(12345);
            s.push(pool[(seed >> 16) as usize % pool.len()]);
        }
        let _ = compose(&s);
        let mut out = String::new();
        let _ = spell(&s, Style::Post1956, &mut out);
    }
}

#[test]
fn letters_of_a_word_then_marks_then_tones() {
    let line = compose("bà bế bé").expect("phrase");
    let names: Vec<_> = line.items().map(|i| i.glyph.name).collect();
    assert_eq!(names, ["b", "a", "T_HUYEN", "b", "e", "hat", "T_SAC", "b", "e", "T_SAC"]);
    assert_eq!(line.letters, 6);
    let line = compose("bé vẽ Mè").expect("phrase");
    assert!(line.had_upper);
    let line = compose("nghỉ").expect("word");
    let names: Vec<_> = line.items().map(|i| i.glyph.name).collect();
    assert_eq!(names, ["n", "g", "h", "i", "T_HOI"], "no dot on i under a tone");
    let line = compose("đi").expect("word");
    let names: Vec<_> = line.items().map(|i| i.glyph.name).collect();
    assert_eq!(names, ["d", "i", "bar", "dot"]);
}

/// Telex id of a text (aa â, aw ă, ee ê, oo ô, ow ơ, uw ư, dd đ; f s r x j tones; ' ' → '_').
fn telex(text: &str) -> String {
    let mut out = String::new();
    for word in text.split(' ') {
        if !out.is_empty() {
            out.push('_');
        }
        let mut tone = Tone::None;
        for r in letters(word) {
            let l: Letter = r.expect("letter").expect("no space");
            let b = if l.upper { (l.base as char).to_ascii_uppercase() } else { l.base as char };
            out.push(b);
            match l.mark {
                Some(Mark::Hat) => out.push(l.base as char),
                Some(Mark::Breve) | Some(Mark::Horn) => out.push('w'),
                Some(Mark::Bar) => out.push('d'),
                _ => {}
            }
            if l.tone != Tone::None {
                tone = l.tone;
            }
        }
        out.push_str(match tone {
            Tone::None => "",
            Tone::Huyen => "f",
            Tone::Sac => "s",
            Tone::Hoi => "r",
            Tone::Nga => "x",
            Tone::Nang => "j",
        });
    }
    out
}

#[test]
fn course_is_complete_and_ids_are_telex() {
    let mut ids = HashSet::new();
    for l in LESSONS {
        assert!(ids.insert(l.id), "duplicate id {}", l.id);
        assert!(l.id.is_ascii() && !l.id.is_empty());
        assert!(compose(l.text).is_ok(), "{}: {:?}", l.id, compose(l.text).err());
        if glyphs::by_name(l.text).is_none() {
            assert_eq!(l.id, telex(l.text), "id of {}", l.text);
        }
    }
    let n = |s| curriculum::stage(s).count();
    assert_eq!(n(0), 13);
    assert_eq!(n(1), 12 + 5);
    assert_eq!(n(2), 10);
    // stage 3: 17 consonants + 37 words
    assert_eq!(curriculum::stage(3).filter(|l| l.title.starts_with("Chữ")).count(), 17);
    // every one of the 29 letters is taught in stage 1 or 3
    for a in compose::ALPHABET {
        assert!(LESSONS.iter().any(|l| l.text == a && (l.stage == 1 || l.stage == 3)), "{a} missing");
    }
    // digits in the spec's order
    let d: String = curriculum::stage(2).map(|l| l.text).collect();
    assert_eq!(d, "1740692358");
    assert_eq!(curriculum::next("S13").id, "o");
    assert_eq!(curriculum::next(LESSONS[LESSONS.len() - 1].id).id, "S01");
}

fn sp(t: &str, s: Style) -> String {
    let mut o = String::new();
    spell(t, s, &mut o).expect("spell");
    o
}

#[test]
fn spelling_both_styles() {
    // the spec's examples
    assert_eq!(sp("ba", Style::Post1956), "bờ, a, ba");
    assert_eq!(sp("cá", Style::Post1956), "cờ, a, ca, sắc, cá");
    assert_eq!(sp("ba", Style::Pre1956), "bê, a, ba");
    assert_eq!(sp("mẹ", Style::Pre1956), "em, e, me, nặng, mẹ");
    // digraphs and special onsets
    assert_eq!(sp("nghỉ", Style::Post1956), "ngờ kép, i, nghi, hỏi, nghỉ");
    assert_eq!(sp("gió", Style::Post1956), "giờ, o, gio, sắc, gió");
    assert_eq!(sp("gì", Style::Post1956), "gờ, i, gi, huyền, gì");
    assert_eq!(sp("quê", Style::Post1956), "quờ, ê, quê");
    assert_eq!(sp("đỏ", Style::Post1956), "đờ, o, đo, hỏi, đỏ");
    assert_eq!(sp("bà bế bé", Style::Post1956), "bờ, a, ba, huyền, bà; bờ, ê, bê, sắc, bế; bờ, e, be, sắc, bé");
    assert_eq!(sp("Mè", Style::Post1956), "mờ, e, me, huyền, mè");
    // single letters / digraph lessons / tones on a bare vowel
    assert_eq!(sp("b", Style::Post1956), "bờ");
    assert_eq!(sp("b", Style::Pre1956), "bê");
    assert_eq!(sp("ngh", Style::Post1956), "ngờ kép");
    assert_eq!(sp("ă", Style::Post1956), "á");
    assert_eq!(sp("â", Style::Post1956), "ớ");
    assert_eq!(sp("y", Style::Post1956), "i dài");
    assert_eq!(sp("o", Style::Post1956), "o");
    assert_eq!(sp("ó", Style::Post1956), "o, sắc, ó");
    assert_eq!(sp("7", Style::Post1956), "7");
    for l in LESSONS {
        if glyphs::by_name(l.text).is_none() {
            assert!(!sp(l.text, Style::Post1956).is_empty(), "{}", l.id);
            assert!(!sp(l.text, Style::Pre1956).is_empty(), "{}", l.id);
        }
    }
}

#[test]
fn animator_walks_every_stroke_at_even_speed() {
    let step = 3 * 16; // 3 units
    for l in LESSONS {
        for slant in [0u8, 15] {
            let line = compose(l.text).expect("text");
            let total: usize = line.items().map(|i| i.glyph.strokes.len()).sum();
            let mut anim = Animator::new(&line, slant, step);
            let (mut downs, mut ups, mut last) = (0, 0, (0i32, 0i32));
            let mut pen_down = false;
            let mut stroke_pts = 0;
            for ev in anim.by_ref() {
                match ev {
                    Pen::Down { x, y, .. } => {
                        assert!(!pen_down, "{}: down twice", l.id);
                        pen_down = true;
                        downs += 1;
                        last = (x, y);
                        stroke_pts = 0;
                    }
                    Pen::To { x, y } => {
                        assert!(pen_down);
                        let d2 = ((x - last.0) as i64).pow(2) + ((y - last.1) as i64).pow(2);
                        // along the path the spacing is exactly `step`; chord rounding may add a fraction
                        assert!(d2 <= (step as i64 + 4).pow(2), "{}: jump {}", l.id, (d2 as f64).sqrt());
                        last = (x, y);
                        stroke_pts += 1;
                    }
                    Pen::Up => {
                        assert!(pen_down && stroke_pts > 0, "{}: empty stroke", l.id);
                        pen_down = false;
                        ups += 1;
                    }
                }
            }
            assert!(anim.error.is_none(), "{}: {:?}", l.id, anim.error);
            assert_eq!((downs, ups), (total, total), "{}", l.id);
        }
    }
}
