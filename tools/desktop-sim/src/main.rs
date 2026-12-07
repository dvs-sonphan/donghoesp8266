//! Tập viết desktop simulator.
//!   desktop-sim --export-sheets <dir>   review PNGs (M2 visual gate)
//!   desktop-sim --port 8080             the /write page + /api/write/* on 0.0.0.0, with a live
//!                                        emulated screen at /api/sim/screen.png
mod canvas;
mod render;
mod screen;
mod server;
mod sheets;

use std::path::PathBuf;

const FONT_PATHS: [&str; 3] = [
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/TTF/DejaVuSans.ttf",
    "/Library/Fonts/Arial Unicode.ttf",
];

pub fn load_font() -> fontdue::Font {
    for p in FONT_PATHS {
        if let Ok(bytes) = std::fs::read(p) {
            if let Ok(f) = fontdue::Font::from_bytes(bytes, fontdue::FontSettings::default()) {
                return f;
            }
        }
    }
    eprintln!("desktop-sim: no DejaVuSans.ttf found (needed for labels); tried {FONT_PATHS:?}");
    std::process::exit(2);
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let font = load_font();
    let mut i = 1;
    let mut did = false;
    while i < args.len() {
        match args[i].as_str() {
            "--export-sheets" => {
                let dir = PathBuf::from(args.get(i + 1).map_or("/tmp/vnch_sheets", |s| s.as_str()));
                match sheets::export(&dir, &font) {
                    Ok(files) => files.iter().for_each(|f| println!("{f}")),
                    Err(e) => {
                        eprintln!("export failed: {e}");
                        std::process::exit(1);
                    }
                }
                did = true;
                i += 2;
            }
            "--port" => {
                let port = args.get(i + 1).and_then(|p| p.parse().ok()).unwrap_or(8080);
                server::serve(port, font);
                return;
            }
            _ => {
                eprintln!("usage: desktop-sim --export-sheets <dir> | --port <n>");
                std::process::exit(2);
            }
        }
    }
    if !did {
        eprintln!("usage: desktop-sim --export-sheets <dir> | --port <n>");
    }
}
