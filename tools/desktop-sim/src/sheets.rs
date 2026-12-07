//! Review sheets for the M2 visual gate (docs/rust_migration_plan.md):
//! 01 strokes, 02 digits, 03 letters upright, 04 letters slanted 15°, 05 words, plus
//! 06 tones on vowels and 07 the emulated 240×320 screen.

use std::path::Path;

use vnch_writing::compose::{self, compose};
use vnch_writing::curriculum;
use vnch_writing::{Y_MAX, Y_MIN};

use crate::canvas::{Canvas, Rgb};
use crate::render::{self, Ink, View, PAPER};
use crate::screen;

const S: f32 = 1.25; // pixels per glyph unit on the sheets
const LABEL: f32 = 22.0;
const TITLE: f32 = 26.0;

struct Cell {
    text: String,
    label: String,
    slant: u8,
}

fn cell(text: &str, label: &str, slant: u8) -> Cell {
    Cell { text: text.to_string(), label: label.to_string(), slant }
}

fn sheet(font: &fontdue::Font, title: &str, cells: &[Cell], cols: usize, marks: bool) -> Canvas {
    let band = ((Y_MAX - Y_MIN) as f32 * S).ceil() as i32;
    let pad = 14;
    let paths: Vec<_> = cells
        .iter()
        .map(|c| {
            let line = compose(&c.text).unwrap_or_else(|e| panic!("{}: {e:?}", c.text));
            render::stroke_paths(&line, c.slant, 4)
        })
        .collect();
    let maxw = paths.iter().map(|p| render::x_extent(p)).map(|(a, b)| b - a).fold(0.0, f32::max);
    let cw = (maxw * S) as i32 + 2 * pad + 40;
    let ch = band + 2 * pad + LABEL as i32 + 10;
    let rows = cells.len().div_ceil(cols);
    let top = TITLE as i32 + 24;
    let mut c = Canvas::new(cols * cw as usize, top as usize + rows * ch as usize, Rgb::hex(0xFFFFFF));
    c.text(font, title, 12.0, 8.0, TITLE, Rgb::hex(0x333333));
    for (i, (cl, p)) in cells.iter().zip(&paths).enumerate() {
        let (x0, y0) = ((i % cols) as i32 * cw, top + (i / cols) as i32 * ch);
        c.fill_rect(x0 + 4, y0 + 4, cw - 8, ch - 8, PAPER);
        let base = y0 as f32 + pad as f32 + LABEL + Y_MAX as f32 * S;
        let (lo, hi) = render::x_extent(p);
        let ox = x0 as f32 + (cw as f32 - (hi - lo) * S) / 2.0 - lo * S;
        let v = View { ox, base, s: S };
        render::grid(&mut c, v, x0 + 4, x0 + cw - 5, y0 + 4, y0 + ch - 5, ox);
        render::draw_review(&mut c, font, p, v, 5.0 * S, Ink::Multi, marks);
        let fit = (LABEL * (cw as f32 - 20.0) / Canvas::text_width(font, &cl.label, LABEL)).min(LABEL);
        c.text(font, &cl.label, x0 as f32 + 10.0, y0 as f32 + 6.0, fit, Rgb::hex(0x333333));
    }
    c
}

pub fn export(dir: &Path, font: &fontdue::Font) -> std::io::Result<Vec<String>> {
    std::fs::create_dir_all(dir)?;
    let mut written = Vec::new();
    let mut save = |name: &str, c: &Canvas| -> std::io::Result<()> {
        c.save_png(&dir.join(name))?;
        written.push(format!("{}/{} ({}×{})", dir.display(), name, c.w, c.h));
        Ok(())
    };
    let strokes: Vec<Cell> = curriculum::stage(0).map(|l| cell(l.text, &format!("{} {}", l.id, l.title), 0)).collect();
    save("01_strokes.png", &sheet(font, "13 nét cơ bản — chấm đỏ: đặt bút, mũi tên: chiều viết", &strokes, 7, true))?;
    let digits: Vec<Cell> = curriculum::stage(2).map(|l| cell(l.text, l.text, 0)).collect();
    save("02_digits.png", &sheet(font, "Chữ số (thứ tự dạy: 1 7 4 0 6 9 2 3 5 8)", &digits, 10, true))?;
    let up: Vec<Cell> = compose::ALPHABET.iter().map(|a| cell(a, a, 0)).collect();
    save("03_letters_upright.png", &sheet(font, "29 chữ cái thường — chữ đứng 0°", &up, 8, true))?;
    let sl: Vec<Cell> = compose::ALPHABET.iter().map(|a| cell(a, a, 15)).collect();
    save("04_letters_slanted.png", &sheet(font, "29 chữ cái thường — chữ nghiêng 15°", &sl, 8, true))?;
    let words = ["ba", "má", "bà", "bé", "cá", "nhà", "Mè", "nghỉ", "bà bế bé", "bé vẽ Mè"];
    let mut wc: Vec<Cell> = Vec::new();
    for w in words {
        wc.push(cell(w, &format!("{w} — đứng"), 0));
        wc.push(cell(w, &format!("{w} — nghiêng"), 15));
    }
    save("05_words_sample.png", &sheet(font, "Tiếng & cụm từ (Em Học Vần) — chữ hoa M tạm vẽ bằng m thường", &wc, 2, false))?;
    let mut tones: Vec<Cell> = curriculum::stage(1)
        .filter(|l| l.id.starts_with("T_"))
        .map(|l| cell(l.text, l.title, 0))
        .collect();
    for v in ["a", "ă", "â", "e", "ê", "i", "o", "ô", "ơ", "u", "ư", "y"] {
        for t in ["", "\u{300}", "\u{301}", "\u{309}", "\u{303}", "\u{323}"] {
            let s: String = format!("{v}{t}");
            tones.push(cell(&s, &s, 0));
        }
    }
    save("06_tones_on_vowels.png", &sheet(font, "Dấu thanh & dấu phụ trên nguyên âm", &tones, 12, false))?;
    // the emulated screen: a few lessons, upright and slanted, finished and mid-stroke
    let shots: [(&str, u8, Ink, u8, f32, bool); 8] = [
        ("a", 0, Ink::Multi, 2, 1.0, false),
        ("a", 15, Ink::Multi, 2, 0.55, false),
        ("S07", 0, Ink::Purple, 0, 1.0, false),
        ("bà", 0, Ink::Multi, 3, 1.0, false),
        ("nghỉ", 15, Ink::Blue, 4, 1.0, false),
        ("bà bế bé", 0, Ink::Multi, 5, 1.0, false),
        ("bé vẽ Mè", 15, Ink::Purple, 1, 0.7, false),
        ("g", 0, Ink::Multi, 1, 1.0, true),
    ];
    let k = 2usize;
    let mut sc = Canvas::new(4 * (screen::W * k + 16), 2 * (screen::H * k + 40) + 40, Rgb::hex(0x202124));
    sc.text(font, "Màn hình 240×320 giả lập (RGB565, phóng 2×) — tiêu đề: cá + giờ phiên; chân: mực + dáng chữ", 12.0, 8.0, 22.0, Rgb::hex(0xEEEEEE));
    for (i, (t, slant, ink, fish, frac, hidden)) in shots.iter().enumerate() {
        let line = compose(t).unwrap_or_else(|e| panic!("{t}: {e:?}"));
        let l = screen::layout(&line, *slant);
        let total = screen::total_points(&screen::pen_points(&line, *slant, &l));
        let f = screen::Frame {
            line: &line,
            slant: *slant,
            ink: *ink,
            fish: *fish,
            goal: 5,
            clock_ms: Some(200_000),
            progress: if *frac >= 1.0 { usize::MAX } else { (total as f32 * frac) as usize },
            hidden: *hidden,
            ligatures: false,
        };
        let img = screen::render(&f, font);
        let (x, y) = ((i % 4) * (screen::W * k + 16) + 8, 40 + (i / 4) * (screen::H * k + 40));
        sc.blit(&img, x as i32, y as i32 + 30, k);
        let cap = format!("{t} · {} · {}", if *slant != 0 { "nghiêng" } else { "đứng" }, if *hidden { "tập nhớ" } else if *frac < 1.0 { "đang viết" } else { ink.name() });
        sc.text(font, &cap, x as f32, y as f32 + 4.0, 20.0, Rgb::hex(0xEEEEEE));
    }
    save("07_screen.png", &sc)?;
    Ok(written)
}
