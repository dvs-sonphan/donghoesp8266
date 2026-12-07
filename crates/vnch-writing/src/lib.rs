//! Tập viết VNCH: handwriting practice for a 5-year-old after the pre-1975 Southern primers.
//!
//! Single source of truth for the stroke data (`glyphs`), the course (`curriculum`), Vietnamese
//! text layout (`compose`), the 15° slant (`slant`), pen animation (`animator`), the lesson
//! session (`session`) and spelling aloud (`spell`). `no_std`, no allocation, integer maths only:
//! `tools/asset-builder` turns it into PROGMEM tables for the ESP8266 firmware, `tools/desktop-sim`
//! draws it on a simulated 240×320 screen.
#![no_std]
#![deny(clippy::unwrap_used)]

pub mod animator;
pub mod compose;
pub mod curriculum;
pub mod glyphs;
pub mod layout;
pub mod path;
pub mod session;
pub mod slant;
pub mod spell;

/// 1 ô ly in glyph units.
pub const UNIT: i16 = 32;
/// Lowest and highest y any point may reach (3 ô ly below, 5 above the baseline).
pub const Y_MIN: i16 = -96;
pub const Y_MAX: i16 = 160;
