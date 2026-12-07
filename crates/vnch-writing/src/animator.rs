//! Pen animation at constant speed along the strokes of a composed line.
//!
//! The animator walks every stroke in writing order (line items in order, strokes in glyph order)
//! and yields pen events spaced `step` apart along the path. Quads are flattened into
//! `QUAD_CHORDS` chords; all arithmetic is integer (positions in 1/16 glyph units), so the
//! firmware port gives the same points.

use crate::compose::{Item, Line};
use crate::path::{isqrt, quad_at16, PathError, PathIter, Seg, P};
use crate::slant::place;

pub const QUAD_CHORDS: i32 = 16;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Pen {
    /// Pen put down at the start of a stroke. `stroke` counts body strokes of the item's glyph.
    Down { x: i32, y: i32, item: u8, stroke: u8 },
    To { x: i32, y: i32 },
    /// Stroke finished (pen at its end point).
    Up,
}

#[derive(Clone, Copy, Debug)]
enum Src {
    None,
    Line,
    Quad { p0: P, c: P, k: i32 },
}

pub struct Animator<'a> {
    line: &'a Line,
    slant: u8,
    step: i32,
    item: usize,
    stroke: usize,
    cur_item: Option<Item>,
    path: Option<PathIter<'static>>,
    cur: P,    // last segment end (placed, units)
    src: Src,  // remaining vertices of the current segment
    a: (i32, i32), // chord start (1/16)
    b: (i32, i32), // chord end
    len: i32,  // chord length
    u: i32,    // consumed along the chord
    need: i32, // distance to the next emitted point
    up: bool,
    pub error: Option<PathError>,
}

impl<'a> Animator<'a> {
    /// `step16`: spacing of pen points in 1/16 glyph units (16 = one unit), at least 1.
    pub fn new(line: &'a Line, slant_deg: u8, step16: i32) -> Self {
        Animator {
            line,
            slant: slant_deg,
            step: step16.max(1),
            item: 0,
            stroke: 0,
            cur_item: None,
            path: None,
            cur: P::default(),
            src: Src::None,
            a: (0, 0),
            b: (0, 0),
            len: 0,
            u: 0,
            need: 0,
            up: false,
            error: None,
        }
    }

    fn placed(&self, p: P) -> P {
        let it = self.cur_item.as_ref().map(|i| (i.x, i.y)).unwrap_or((0, 0));
        place(p, it.0, it.1, self.slant)
    }

    /// Open the next stroke; returns the Down event, or None when everything is drawn.
    fn open_stroke(&mut self) -> Option<Pen> {
        loop {
            let it = *self.line.items().nth(self.item)?;
            if self.stroke < it.glyph.strokes.len() {
                self.cur_item = Some(it);
                let mut path = PathIter::new(it.glyph.strokes[self.stroke]);
                let first = match path.next() {
                    Some(Ok(Seg::Move(p))) => p,
                    Some(Err(e)) => {
                        self.error = Some(e);
                        return None;
                    }
                    _ => {
                        self.error = Some(PathError::MissingMove);
                        return None;
                    }
                };
                let p = self.placed(first);
                self.cur = p;
                self.path = Some(path);
                self.src = Src::None;
                let v = (p.x as i32 * 16, p.y as i32 * 16);
                self.a = v;
                self.b = v;
                self.len = 0;
                self.u = 0;
                self.need = self.step;
                let n = self.stroke as u8;
                self.stroke += 1;
                return Some(Pen::Down { x: v.0, y: v.1, item: self.item as u8, stroke: n });
            }
            self.item += 1;
            self.stroke = 0;
        }
    }

    /// Next polyline vertex of the current stroke (1/16 units), None at stroke end.
    fn next_vertex(&mut self) -> Option<(i32, i32)> {
        loop {
            match self.src {
                Src::Line => {
                    self.src = Src::None;
                    return Some((self.cur.x as i32 * 16, self.cur.y as i32 * 16));
                }
                Src::Quad { p0, c, k } => {
                    let v = quad_at16(p0, c, self.cur, k, QUAD_CHORDS);
                    self.src = if k < QUAD_CHORDS { Src::Quad { p0, c, k: k + 1 } } else { Src::None };
                    return Some(v);
                }
                Src::None => {
                    let seg = match self.path.as_mut()?.next()? {
                        Ok(s) => s,
                        Err(e) => {
                            self.error = Some(e);
                            return None;
                        }
                    };
                    match seg {
                        Seg::Move(_) => {
                            self.error = Some(PathError::BadCommand(0));
                            return None;
                        }
                        Seg::Line(p) => {
                            self.cur = self.placed(p);
                            self.src = Src::Line;
                        }
                        Seg::Quad(c, p) => {
                            let p0 = self.cur;
                            let c = self.placed(c);
                            self.cur = self.placed(p);
                            self.src = Src::Quad { p0, c, k: 1 };
                        }
                    }
                }
            }
        }
    }
}

impl Iterator for Animator<'_> {
    type Item = Pen;
    fn next(&mut self) -> Option<Pen> {
        if self.up {
            self.up = false;
            self.path = None;
            return Some(Pen::Up);
        }
        if self.path.is_none() {
            return self.open_stroke();
        }
        loop {
            let left = self.len - self.u;
            if left >= self.need {
                self.u += self.need;
                self.need = self.step;
                let (dx, dy) = (self.b.0 - self.a.0, self.b.1 - self.a.1);
                let x = self.a.0 + (dx as i64 * self.u as i64 / self.len as i64) as i32;
                let y = self.a.1 + (dy as i64 * self.u as i64 / self.len as i64) as i32;
                return Some(Pen::To { x, y });
            }
            self.need -= left;
            match self.next_vertex() {
                Some(v) => {
                    self.a = self.b;
                    self.b = v;
                    let (dx, dy) = ((v.0 - self.a.0) as i64, (v.1 - self.a.1) as i64);
                    // rounded to nearest: flooring would bias every chord short
                    self.len = isqrt(4 * (dx * dx + dy * dy) as u64).div_ceil(2) as i32;
                    self.u = 0;
                }
                None => {
                    // end of stroke: finish exactly at the end point
                    self.up = true;
                    if self.need < self.step {
                        self.need = self.step;
                        return Some(Pen::To { x: self.b.0, y: self.b.1 });
                    }
                    return self.next();
                }
            }
        }
    }
}
