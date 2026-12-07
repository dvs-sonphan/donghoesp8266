//! Stroke paths: a tiny SVG-like text form (authoring) expanded to MOVE / LINE / QUAD segments (data).
//!
//! Commands (integers, glyph units: 1 ô ly = 32, y up, y = 0 on đường kẻ 1):
//! - `M x y`               pen down at (x, y) (first command of every stroke)
//! - `L x y`               straight line
//! - `Q cx cy x y`         quadratic Bézier
//! - `E cx cy rx ry a0 a1` elliptical arc around (cx, cy), angles in degrees (0 = right, 90 = up);
//!   a1 > a0 runs counter-clockwise. Expanded to quads of at most 45° each. Its start point must
//!   be the current pen point (within 1 unit), or it may open a stroke (then it implies `M`).
//!
//! Everything is integer arithmetic (no FPU on the ESP8266, and the firmware must reproduce it).

/// A point in glyph units.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub struct P {
    pub x: i16,
    pub y: i16,
}

impl P {
    pub const fn new(x: i16, y: i16) -> Self {
        P { x, y }
    }
}

/// One segment of a stroke. `Move` only opens a stroke.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Seg {
    Move(P),
    Line(P),
    /// control, end
    Quad(P, P),
}

impl Seg {
    pub fn end(&self) -> P {
        match *self {
            Seg::Move(p) | Seg::Line(p) | Seg::Quad(_, p) => p,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PathError {
    BadCommand(usize),
    BadNumber(usize),
    MissingMove,
    ArcNotContinuous(usize),
    Overflow,
}

/// sin(d°) in Q14 for d = 0..=90.
const SIN_Q14: [i32; 91] = [
    0, 286, 572, 857, 1143, 1428, 1713, 1997, 2280, 2563, 2845, 3126, 3406, 3686, 3964, 4240, 4516, 4790, 5063,
    5334, 5604, 5872, 6138, 6402, 6664, 6924, 7182, 7438, 7692, 7943, 8192, 8438, 8682, 8923, 9162, 9397, 9630,
    9860, 10087, 10311, 10531, 10749, 10963, 11174, 11381, 11585, 11786, 11982, 12176, 12365, 12551, 12733,
    12911, 13085, 13255, 13421, 13583, 13741, 13894, 14044, 14189, 14330, 14466, 14598, 14726, 14849, 14968,
    15082, 15191, 15296, 15396, 15491, 15582, 15668, 15749, 15826, 15897, 15964, 16026, 16083, 16135, 16182,
    16225, 16262, 16294, 16322, 16344, 16362, 16374, 16382, 16384,
];

/// sin of an angle in centidegrees (any sign), Q14, linear between whole degrees.
fn sin_cd(cd: i32) -> i32 {
    let a = cd.rem_euclid(36000);
    let (q, r) = (a / 9000, a % 9000);
    // angle within the quadrant, mirrored for quadrants 1 and 3
    let t = if q % 2 == 0 { r } else { 9000 - r };
    let (d, f) = ((t / 100) as usize, t % 100);
    let v = if d >= 90 { SIN_Q14[90] } else { SIN_Q14[d] + (SIN_Q14[d + 1] - SIN_Q14[d]) * f / 100 };
    if q < 2 {
        v
    } else {
        -v
    }
}

fn cos_cd(cd: i32) -> i32 {
    sin_cd(cd + 9000)
}

/// Round a / b to nearest (b > 0).
fn div_round(a: i64, b: i64) -> i64 {
    if a >= 0 {
        (a + b / 2) / b
    } else {
        -((-a + b / 2) / b)
    }
}

#[derive(Clone, Copy, Debug)]
struct Arc {
    cx: i32,
    cy: i32,
    rx: i32,
    ry: i32,
    a0: i32, // centidegrees
    step: i32,
    left: u8,
}

impl Arc {
    fn point(&self, cd: i32) -> P {
        P::new(
            (self.cx as i64 + div_round(self.rx as i64 * cos_cd(cd) as i64, 16384)) as i16,
            (self.cy as i64 + div_round(self.ry as i64 * sin_cd(cd) as i64, 16384)) as i16,
        )
    }
    /// The quad for the next piece; advances the arc.
    fn next_piece(&mut self) -> Seg {
        let (s, e) = (self.a0, self.a0 + self.step);
        let m = (s + e) / 2;
        // control = centre + radius * dir(m) / cos(half step)
        let half = cos_cd((self.step / 2).abs());
        let cx = self.cx as i64 + div_round(self.rx as i64 * cos_cd(m) as i64, half as i64);
        let cy = self.cy as i64 + div_round(self.ry as i64 * sin_cd(m) as i64, half as i64);
        self.a0 = e;
        self.left -= 1;
        Seg::Quad(P::new(cx as i16, cy as i16), self.point(e))
    }
}

/// Iterates the segments of one stroke path. Never allocates.
#[derive(Clone, Debug)]
pub struct PathIter<'a> {
    src: &'a [u8],
    pos: usize,
    cur: Option<P>,
    arc: Option<Arc>,
    failed: bool,
}

impl<'a> PathIter<'a> {
    pub fn new(src: &'a str) -> Self {
        PathIter { src: src.as_bytes(), pos: 0, cur: None, arc: None, failed: false }
    }

    fn skip_ws(&mut self) {
        while self.pos < self.src.len() && (self.src[self.pos] == b' ' || self.src[self.pos] == b',') {
            self.pos += 1;
        }
    }

    fn num(&mut self) -> Result<i32, PathError> {
        self.skip_ws();
        let start = self.pos;
        let mut neg = false;
        if self.pos < self.src.len() && self.src[self.pos] == b'-' {
            neg = true;
            self.pos += 1;
        }
        let mut v: i32 = 0;
        let digits = self.pos;
        while self.pos < self.src.len() && self.src[self.pos].is_ascii_digit() {
            v = v * 10 + (self.src[self.pos] - b'0') as i32;
            if v > 4000 {
                return Err(PathError::Overflow);
            }
            self.pos += 1;
        }
        if self.pos == digits {
            return Err(PathError::BadNumber(start));
        }
        Ok(if neg { -v } else { v })
    }

    fn pt(&mut self) -> Result<P, PathError> {
        let x = self.num()?;
        let y = self.num()?;
        Ok(P::new(x as i16, y as i16))
    }

    fn step(&mut self) -> Option<Result<Seg, PathError>> {
        if let Some(arc) = self.arc.as_mut() {
            let seg = arc.next_piece();
            if arc.left == 0 {
                self.arc = None;
            }
            self.cur = Some(seg.end());
            return Some(Ok(seg));
        }
        self.skip_ws();
        if self.pos >= self.src.len() {
            return None;
        }
        let at = self.pos;
        let cmd = self.src[self.pos];
        self.pos += 1;
        let r = match cmd {
            b'M' => {
                if self.cur.is_some() {
                    return Some(Err(PathError::BadCommand(at)));
                }
                self.pt().map(Seg::Move)
            }
            b'L' | b'Q' if self.cur.is_none() => Err(PathError::MissingMove),
            b'L' => self.pt().map(Seg::Line),
            b'Q' => self.pt().and_then(|c| self.pt().map(|e| Seg::Quad(c, e))),
            b'E' => return Some(self.arc_cmd(at)),
            _ => Err(PathError::BadCommand(at)),
        };
        if let Ok(s) = r {
            self.cur = Some(s.end());
        }
        Some(r)
    }

    fn arc_cmd(&mut self, at: usize) -> Result<Seg, PathError> {
        let mut v = [0i32; 6];
        for x in v.iter_mut() {
            *x = self.num()?;
        }
        let [cx, cy, rx, ry, a0, a1] = v;
        let span = (a1 - a0) * 100;
        if span == 0 || rx <= 0 || ry <= 0 {
            return Err(PathError::BadNumber(at));
        }
        let pieces = (span.abs() + 4499) / 4500;
        let mut arc = Arc { cx, cy, rx, ry, a0: a0 * 100, step: span / pieces, left: pieces as u8 };
        // span / pieces truncates: the arc may end up to `pieces` centidegrees short of a1 (< 0.1°)
        let start = arc.point(arc.a0);
        match self.cur {
            None => {
                self.cur = Some(start);
                self.arc = Some(arc);
                Ok(Seg::Move(start))
            }
            Some(c) => {
                if (c.x - start.x).abs() > 1 || (c.y - start.y).abs() > 1 {
                    return Err(PathError::ArcNotContinuous(at));
                }
                let seg = arc.next_piece();
                if arc.left > 0 {
                    self.arc = Some(arc);
                }
                self.cur = Some(seg.end());
                Ok(seg)
            }
        }
    }
}

impl Iterator for PathIter<'_> {
    type Item = Result<Seg, PathError>;
    fn next(&mut self) -> Option<Self::Item> {
        if self.failed {
            return None;
        }
        let r = self.step();
        if matches!(r, Some(Err(_))) {
            self.failed = true;
        }
        r
    }
}

/// Integer square root (floor).
pub fn isqrt(v: u64) -> u64 {
    if v < 2 {
        return v;
    }
    let mut x = v;
    let mut y = x.div_ceil(2);
    while y < x {
        x = y;
        y = (x + v / x) / 2;
    }
    x
}

/// Point on a quad at t = k / n, in 1/16 units.
pub fn quad_at16(p0: P, c: P, p1: P, k: i32, n: i32) -> (i32, i32) {
    let (a, b, d) = ((n - k) * (n - k), 2 * k * (n - k), k * k);
    let nn = (n * n) as i64;
    let f = |u: i16, v: i16, w: i16| -> i32 {
        div_round((a as i64 * u as i64 + b as i64 * v as i64 + d as i64 * w as i64) * 16, nn) as i32
    };
    (f(p0.x, c.x, p1.x), f(p0.y, c.y, p1.y))
}

/// Calls `f` with the flattened polyline of a path (1/16 units), `n` chords per quad.
/// Returns the first error, if any.
pub fn flatten16(path: &str, n: i32, mut f: impl FnMut(i32, i32)) -> Result<(), PathError> {
    let mut cur = P::default();
    for s in PathIter::new(path) {
        match s? {
            Seg::Move(p) | Seg::Line(p) => {
                f(p.x as i32 * 16, p.y as i32 * 16);
                cur = p;
            }
            Seg::Quad(c, p) => {
                for k in 1..=n {
                    let (x, y) = quad_at16(cur, c, p, k, n);
                    f(x, y);
                }
                cur = p;
            }
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn trig_table() {
        assert_eq!(sin_cd(0), 0);
        assert_eq!(sin_cd(9000), 16384);
        assert_eq!(sin_cd(18000), 0);
        assert_eq!(sin_cd(27000), -16384);
        assert_eq!(cos_cd(0), 16384);
        assert_eq!(sin_cd(-9000), -16384);
        assert!((sin_cd(4550) - 11686).abs() <= 2); // sin 45.5° = 0.713250 → 11686
    }

    #[test]
    fn arc_full_circle_is_round_and_closed() {
        let mut pts = [(0i32, 0i32); 256];
        let mut n = 0;
        flatten16("E 0 0 100 100 0 360", 16, |x, y| {
            pts[n] = (x, y);
            n += 1;
        })
        .expect("path");
        assert_eq!(n, 1 + 8 * 16);
        assert_eq!(pts[0], pts[n - 1]);
        for &(x, y) in &pts[..n] {
            let r = isqrt((x as i64 * x as i64 + y as i64 * y as i64) as u64) as i32;
            assert!((r - 1600).abs() <= 10, "radius {r} (1/16 units)");
        }
    }

    #[test]
    fn arc_must_continue_pen() {
        assert!(PathIter::new("M 0 0 E 50 0 10 10 0 90").any(|s| s.is_err()));
        assert!(PathIter::new("M 60 0 E 50 0 10 10 0 90").all(|s| s.is_ok()));
        assert!(PathIter::new("L 1 1").any(|s| s.is_err()));
        assert!(PathIter::new("M 1 1 X").any(|s| s.is_err()));
    }
}
