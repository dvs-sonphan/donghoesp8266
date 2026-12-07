//! The /write page spells words in JavaScript (on the phone, so the ESP8266 stores no spelling).
//! Check it against the Rust reference (crates/vnch-writing/src/spell.rs) with node.

use std::process::Command;

use vnch_writing::curriculum::LESSONS;
use vnch_writing::glyphs;
use vnch_writing::spell::{spell, Style};

#[test]
fn page_spelling_matches_rust() {
    if Command::new("node").arg("--version").output().is_err() {
        eprintln!("node not found: JS spelling NOT checked");
        return;
    }
    let page = include_str!("../../../web/write.html");
    let a = page.find("// ---- spelling").expect("spelling marker");
    let b = page.find("// ---- voice").expect("voice marker");
    let js = &page[a..b];
    let mut words: Vec<String> = LESSONS.iter().filter(|l| glyphs::by_name(l.text).is_none()).map(|l| l.text.to_string()).collect();
    for w in ["gì", "nghỉ", "quả", "Mè", "Thảo My", "Nguyễn", "ă", "â", "y", "ó", "2024", "giữa", "đường", "ỵ"] {
        words.push(w.to_string());
    }
    let script = format!(
        "{js}\nconst W={};for(const w of W){{console.log(spell(w,false));console.log(spell(w,true))}}",
        serde_json::to_string(&words).expect("json")
    );
    let out = Command::new("node").arg("-e").arg(&script).output().expect("node");
    assert!(out.status.success(), "{}", String::from_utf8_lossy(&out.stderr));
    let got = String::from_utf8(out.stdout).expect("utf8");
    let mut lines = got.lines();
    for w in &words {
        for style in [Style::Post1956, Style::Pre1956] {
            let mut want = String::new();
            spell(w, style, &mut want).expect("spell");
            assert_eq!(lines.next().unwrap_or("<missing>"), want, "{w} {style:?}");
        }
    }
}
