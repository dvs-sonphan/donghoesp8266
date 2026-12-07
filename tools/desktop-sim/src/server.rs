//! /write page and /api/write/* (spec §5.2) on localhost, driving the core session, plus
//! /api/sim/screen.png: the emulated 240×320 screen, animated in real time (30 ms ticks).

use std::collections::BTreeMap;
use std::io::Read;
use std::time::Instant;

use serde_json::{json, Value};
use tiny_http::{Header, Method, Request, Response, Server};
use vnch_writing::animator::{Animator, Pen};
use vnch_writing::compose::{compose, ComposeError, Line};
use vnch_writing::curriculum::{self, STAGE_CUSTOM};
use vnch_writing::glyphs::{self, Kind};
use vnch_writing::session::{Config, Event, Phase, Session, BREAK_CLIP};

use crate::canvas::{Canvas, Rgb};
use crate::render::{Ink, PAPER};
use crate::screen;

const PAGE: &str = include_str!("../../../web/write.html");
pub const MAX_BODY: usize = 3072;
const TICK_MS: u32 = 30;

#[derive(Clone, Copy, PartialEq, Eq)]
enum Speed {
    Slow,
    Med,
    Step,
}

#[derive(Clone)]
struct Lesson {
    id: String,
    stage: u8,
    text: String,
    title: String,
    hint: String,
    custom: bool,
}

impl Lesson {
    fn from_course(l: &curriculum::Lesson) -> Self {
        Lesson { id: l.id.into(), stage: l.stage, text: l.text.into(), title: l.title.into(), hint: l.hint.into(), custom: false }
    }
    /// Vietnamese text (spelled aloud), not a stroke / tone drawing.
    fn is_text(&self) -> bool {
        glyphs::by_name(&self.text).is_none()
    }
}

struct Sim {
    t0: Instant,
    lesson: Lesson,
    line: Line,
    slant: u8,
    ink: Ink,
    speed: Speed,
    session: Session,
    anim_from: u32,
    steps: usize,
    drawn: bool,
    clip: &'static str,
    progress: BTreeMap<String, u8>,
    font: fontdue::Font,
}

fn percent_decode(s: &str) -> String {
    let b = s.as_bytes();
    let mut out = Vec::new();
    let mut i = 0;
    while i < b.len() {
        if b[i] == b'%' && i + 2 < b.len() {
            if let Ok(v) = u8::from_str_radix(&s[i + 1..i + 3], 16) {
                out.push(v);
                i += 3;
                continue;
            }
        }
        out.push(if b[i] == b'+' { b' ' } else { b[i] });
        i += 1;
    }
    String::from_utf8_lossy(&out).into_owned()
}

fn compose_message(e: ComposeError) -> &'static str {
    match e {
        ComposeError::Unsupported(_) => "có chữ không phải tiếng Việt (f, j, w, z…)",
        ComposeError::BadMark(_) => "dấu đặt sai chỗ",
        ComposeError::TooLong => "dài quá",
        ComposeError::Empty => "trống",
    }
}

fn bad(msg: &str) -> (u16, Value) {
    (400, json!({ "error": msg }))
}

impl Sim {
    fn now(&self) -> u32 {
        self.t0.elapsed().as_millis() as u32
    }

    fn set_lesson(&mut self, l: Lesson) -> Result<(), ComposeError> {
        self.line = compose(&l.text)?;
        self.lesson = l;
        self.restart_anim();
        Ok(())
    }

    fn restart_anim(&mut self) {
        self.anim_from = self.now();
        self.steps = 1;
        self.drawn = false;
        self.session.reveal();
    }

    fn paths(&self) -> Vec<crate::render::StrokePath> {
        let l = screen::layout(&self.line, self.slant);
        screen::pen_points(&self.line, self.slant, &l)
    }

    /// Pen points drawn so far.
    fn progress_pts(&self, now: u32) -> usize {
        let paths = self.paths();
        match self.speed {
            Speed::Step => paths.iter().take(self.steps).map(|p| p.pts.len()).sum(),
            s => {
                let per_tick = if s == Speed::Slow { 1 } else { 2 };
                (now.wrapping_sub(self.anim_from) / TICK_MS) as usize * per_tick
            }
        }
    }

    fn tick(&mut self) {
        let now = self.now();
        if !self.drawn && self.session.phase == Phase::Writing {
            let total = screen::total_points(&self.paths());
            if self.progress_pts(now) >= total {
                self.drawn = true;
                self.session.drawn(now);
            }
        }
        while let Some(ev) = self.session.tick(now) {
            self.event(ev);
        }
    }

    fn event(&mut self, ev: Event) {
        match ev {
            Event::Celebrate(c) => self.clip = c,
            Event::BreakStart => self.clip = BREAK_CLIP,
            Event::NextLesson => self.next(),
            Event::BreakEnd => self.restart_anim(),
            Event::Fish(_) | Event::HideModel => {}
        }
    }

    fn next(&mut self) {
        if self.lesson.custom {
            self.restart_anim();
        } else {
            let n = Lesson::from_course(curriculum::next(&self.lesson.id));
            let _ = self.set_lesson(n);
        }
    }

    fn state(&mut self) -> Value {
        self.tick();
        let s = &self.session;
        let c = s.cfg;
        json!({
            "active": s.phase != Phase::Idle,
            "phase": match s.phase { Phase::Idle => "idle", Phase::Writing => "writing", Phase::Celebrating => "celebrating", Phase::Break => "break" },
            "fish": s.fish, "goal": c.goal, "remainingMs": s.remaining_ms(), "hidden": s.hidden,
            "lesson": { "id": self.lesson.id, "stage": self.lesson.stage, "text": self.lesson.text, "title": self.lesson.title,
                        "hint": self.lesson.hint, "isText": self.lesson.is_text(), "isCustom": self.lesson.custom },
            "cfg": { "slant": self.slant, "ink": self.ink.name(),
                     "speed": match self.speed { Speed::Slow => "slow", Speed::Med => "med", Speed::Step => "step" },
                     "memory": c.memory, "goal": c.goal, "pomoMin": c.pomo_min, "breakMin": c.break_min },
        })
    }

    fn action(&mut self, a: &str) -> Result<(), (u16, Value)> {
        let now = self.now();
        self.tick();
        match a {
            "start" => {
                self.session.start(now);
                self.restart_anim();
            }
            "stop" => self.session.stop(),
            "reward" => {
                if self.session.phase == Phase::Idle {
                    self.session.start(now);
                }
                if let Some(e) = self.session.reward(now) {
                    self.event(e);
                }
            }
            "replay" => self.restart_anim(),
            "next" => self.next(),
            "step" => {
                self.speed = Speed::Step;
                self.steps += 1;
            }
            "celebrate" => {
                let e = self.session.celebrate(now);
                self.event(e);
            }
            "break" => {
                let e = self.session.take_break(now);
                self.event(e);
            }
            "reveal" => self.session.reveal(),
            _ => return Err(bad("unknown action")),
        }
        Ok(())
    }

    fn route(&mut self, method: &Method, url: &str, body: &str) -> (u16, Value) {
        let (path, query) = url.split_once('?').unwrap_or((url, ""));
        let parse = || serde_json::from_str::<Value>(body).map_err(|_| bad("bad json"));
        match (method, path) {
            (Method::Get, "/api/write") => (200, self.state()),
            (Method::Post, "/api/write") => {
                let v = match parse() {
                    Ok(v) => v,
                    Err(e) => return e,
                };
                let Some(a) = v.get("action").and_then(Value::as_str) else { return bad("action?") };
                match self.action(a) {
                    Ok(()) => (200, self.state()),
                    Err(e) => e,
                }
            }
            (Method::Post, "/api/write/lesson") => {
                let v = match parse() {
                    Ok(v) => v,
                    Err(e) => return e,
                };
                let l = if let Some(id) = v.get("id").and_then(Value::as_str) {
                    match curriculum::by_id(id) {
                        Some(l) => Lesson::from_course(l),
                        None => return bad("unknown lesson"),
                    }
                } else if let Some(t) = v.get("text").and_then(Value::as_str) {
                    let t = t.trim();
                    let n = t.chars().count();
                    if n == 0 || n > 8 {
                        return bad("1–8 ký tự");
                    }
                    Lesson { id: "custom".into(), stage: STAGE_CUSTOM, text: t.into(), title: t.into(), hint: String::new(), custom: true }
                } else {
                    return bad("id or text?");
                };
                if let Err(e) = self.set_lesson(l) {
                    return bad(compose_message(e));
                }
                let now = self.now();
                self.session.resume(now);
                (200, self.state())
            }
            (Method::Post, "/api/write/config") => {
                let v = match parse() {
                    Ok(v) => v,
                    Err(e) => return e,
                };
                let mut c: Config = self.session.cfg;
                if let Some(s) = v.get("slant").and_then(Value::as_u64) {
                    if s != 0 && s != 15 {
                        return bad("slant 0|15");
                    }
                    self.slant = s as u8;
                }
                if let Some(i) = v.get("ink").and_then(Value::as_str) {
                    self.ink = match Ink::parse(i) {
                        Some(i) => i,
                        None => return bad("ink?"),
                    };
                }
                if let Some(s) = v.get("speed").and_then(Value::as_str) {
                    self.speed = match s {
                        "slow" => Speed::Slow,
                        "med" => Speed::Med,
                        "step" => Speed::Step,
                        _ => return bad("speed?"),
                    };
                }
                if let Some(m) = v.get("memory").and_then(Value::as_bool) {
                    c.memory = m;
                }
                if let Some(g) = v.get("goal").and_then(Value::as_u64) {
                    c.goal = g.min(255) as u8;
                }
                if let Some(p) = v.get("pomoMin").and_then(Value::as_u64) {
                    c.pomo_min = p.min(255) as u8;
                }
                if let Some(b) = v.get("breakMin").and_then(Value::as_u64) {
                    c.break_min = b.min(255) as u8;
                }
                self.session.set_config(c);
                self.restart_anim();
                (200, self.state())
            }
            (Method::Get, "/api/write/path") => {
                let q = |k: &str| query.split('&').find_map(|kv| kv.split_once('=').filter(|(n, _)| *n == k).map(|(_, v)| percent_decode(v)));
                let slant = q("slant").map_or(self.slant, |s| if s == "15" { 15 } else { 0 });
                let line = if let Some(id) = q("id") {
                    match curriculum::by_id(&id) {
                        Some(l) => compose(l.text),
                        None => return bad("unknown lesson"),
                    }
                } else if let Some(t) = q("text") {
                    compose(&t)
                } else {
                    Ok(self.line.clone())
                };
                let line = match line {
                    Ok(l) => l,
                    Err(e) => return bad(compose_message(e)),
                };
                let items: Vec<_> = line.items().collect();
                let mut strokes: Vec<Value> = Vec::new();
                let mut pts: Vec<i32> = Vec::new();
                let mut dia = false;
                for ev in Animator::new(&line, slant, 16) {
                    match ev {
                        Pen::Down { x, y, item, .. } => {
                            dia = matches!(items[item as usize].glyph.kind, Kind::Mark | Kind::Tone);
                            pts = vec![x, y];
                        }
                        Pen::To { x, y } => pts.extend([x, y]),
                        Pen::Up => strokes.push(json!({ "d": dia as u8, "p": pts })),
                    }
                }
                (200, json!({ "strokes": strokes }))
            }
            (Method::Get, "/api/write/progress") => (200, json!(self.progress)),
            (Method::Post, "/api/write/progress") => {
                let v = match parse() {
                    Ok(v) => v,
                    Err(e) => return e,
                };
                let (Some(id), Some(s)) = (v.get("id").and_then(Value::as_str), v.get("state").and_then(Value::as_u64)) else {
                    return bad("id, state?");
                };
                if curriculum::by_id(id).is_none() || s > 3 {
                    return bad("unknown lesson or state");
                }
                self.progress.insert(id.into(), s as u8);
                (200, json!({ "ok": true }))
            }
            (Method::Get, "/api/write/curriculum") => {
                let stage = query.strip_prefix("stage=").and_then(|s| s.parse::<u8>().ok()).unwrap_or(0);
                if stage > 4 {
                    return bad("stage 0..4");
                }
                let list: Vec<Value> = curriculum::stage(stage)
                    .map(|l| {
                        json!({ "id": l.id, "text": l.text, "title": l.title, "hint": l.hint,
                                "group": if l.group != 0 { (l.group as char).to_string() } else { String::new() } })
                    })
                    .collect();
                (200, Value::Array(list))
            }
            _ => (404, json!({ "error": "not found" })),
        }
    }

    fn screen_png(&mut self) -> Vec<u8> {
        self.tick();
        let now = self.now();
        let img = match self.session.phase {
            Phase::Idle | Phase::Celebrating | Phase::Break => {
                let mut c = Canvas::new(screen::W, screen::H, Rgb::hex(0x1E2A3A));
                let msg = match self.session.phase {
                    Phase::Idle => "Màn hình Mè".to_string(),
                    Phase::Celebrating => format!("Mè ăn mừng: {}", self.clip),
                    _ => format!("Nghỉ mắt — Mè: {}", self.clip),
                };
                let w = Canvas::text_width(&self.font, &msg, 16.0);
                c.text(&self.font, &msg, (screen::W as f32 - w) / 2.0, 170.0, 16.0, PAPER);
                c
            }
            Phase::Writing => {
                let f = screen::Frame {
                    line: &self.line,
                    slant: self.slant,
                    ink: self.ink,
                    fish: self.session.fish,
                    goal: self.session.cfg.goal,
                    clock_ms: self.session.remaining_ms(),
                    progress: self.progress_pts(now),
                    hidden: self.session.hidden,
                    ligatures: !self.lesson.custom && self.lesson.stage >= 3,
                };
                screen::render(&f, &self.font)
            }
        };
        img.encode_png()
    }
}

fn respond(req: Request, code: u16, ctype: &str, body: Vec<u8>) {
    let h = Header::from_bytes("Content-Type", ctype).expect("header");
    let nc = Header::from_bytes("Cache-Control", "no-store").expect("header");
    let _ = req.respond(Response::from_data(body).with_status_code(code).with_header(h).with_header(nc));
}

pub fn serve(port: u16, font: fontdue::Font) {
    let first = Lesson::from_course(&curriculum::LESSONS[0]);
    let mut sim = Sim {
        t0: Instant::now(),
        line: compose(&first.text).expect("first lesson"),
        lesson: first,
        slant: 0,
        ink: Ink::Multi,
        speed: Speed::Slow,
        session: Session::new(Config::default()),
        anim_from: 0,
        steps: 1,
        drawn: false,
        clip: "",
        progress: BTreeMap::new(),
        font,
    };
    let server = Server::http(("0.0.0.0", port)).unwrap_or_else(|e| {
        eprintln!("cannot listen on port {port}: {e}");
        std::process::exit(1);
    });
    println!("Tập viết simulator: http://localhost:{port}/write");
    for mut req in server.incoming_requests() {
        let url = req.url().to_string();
        let method = req.method().clone();
        let path = url.split('?').next().unwrap_or("").to_string();
        if method == Method::Get && (path == "/write" || path == "/") {
            respond(req, 200, "text/html; charset=utf-8", PAGE.as_bytes().to_vec());
            continue;
        }
        if method == Method::Get && path == "/api/sim/screen.png" {
            let png = sim.screen_png();
            respond(req, 200, "image/png", png);
            continue;
        }
        let mut body = Vec::new();
        let _ = req.as_reader().take(MAX_BODY as u64 + 1).read_to_end(&mut body);
        let (code, v) = if body.len() > MAX_BODY {
            (413, json!({ "error": "body > 3072 B" }))
        } else {
            sim.route(&method, &url, &String::from_utf8_lossy(&body))
        };
        respond(req, code, "application/json", v.to_string().into_bytes());
    }
}
