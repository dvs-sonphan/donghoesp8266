//! Lesson session: fish bar 🐟 (goal 3..8), Mè celebration, micro-pomodoro (write / rest),
//! memory mode (the model hides 5 s after it is drawn). Pure state machine driven by a millisecond
//! clock (`u32`, wrapping), so the firmware and the simulator behave the same.

/// Mè clips (names of `me.act`) that celebrate a full fish bar, in rotation.
pub const CELEBRATE_CLIPS: [&str; 6] = ["feed", "jump", "butterfly", "pounce", "bow", "zoom"];
/// Mè clip shown during a rest.
pub const BREAK_CLIP: &str = "walk";

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Config {
    pub goal: u8,        // 3..=8 fish
    pub pomo_min: u8,    // writing minutes before a rest; 0 = no rests
    pub break_min: u8,   // rest minutes (1..=5)
    pub memory: bool,    // hide the model after it is drawn
    pub memory_ms: u32,  // how long the model stays (5000)
    pub celebrate_ms: u32, // Mè's turn (15..20 s)
}

impl Default for Config {
    fn default() -> Self {
        Config { goal: 5, pomo_min: 5, break_min: 1, memory: false, memory_ms: 5000, celebrate_ms: 18000 }
    }
}

impl Config {
    /// Clamp to the allowed ranges.
    pub fn sanitized(mut self) -> Self {
        self.goal = self.goal.clamp(3, 8);
        self.pomo_min = self.pomo_min.min(30);
        self.break_min = self.break_min.clamp(1, 5);
        self.memory_ms = self.memory_ms.clamp(1000, 30000);
        self.celebrate_ms = self.celebrate_ms.clamp(5000, 30000);
        self
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Phase {
    Idle,
    Writing,
    Celebrating,
    Break,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Event {
    /// A fish was added (count now).
    Fish(u8),
    /// The bar is full: show Mè playing this clip.
    Celebrate(&'static str),
    /// Celebration over: back to writing, go to the next lesson (fish reset).
    NextLesson,
    /// Writing time is up: show Mè resting (`BREAK_CLIP`).
    BreakStart,
    /// Rest over: back to the same lesson.
    BreakEnd,
    /// Memory mode: clear the model, let the child write it from memory.
    HideModel,
}

#[derive(Clone, Debug)]
pub struct Session {
    pub cfg: Config,
    pub phase: Phase,
    pub fish: u8,
    pub hidden: bool,
    until: u32,
    work_ms: u32,
    last: u32,
    hide_at: Option<u32>,
    clip_n: u8,
}

fn reached(now: u32, t: u32) -> bool {
    now.wrapping_sub(t) < 0x8000_0000
}

impl Session {
    pub fn new(cfg: Config) -> Self {
        Session {
            cfg: cfg.sanitized(),
            phase: Phase::Idle,
            fish: 0,
            hidden: false,
            until: 0,
            work_ms: 0,
            last: 0,
            hide_at: None,
            clip_n: 0,
        }
    }

    pub fn set_config(&mut self, cfg: Config) {
        self.cfg = cfg.sanitized();
        if self.fish >= self.cfg.goal {
            self.fish = self.cfg.goal - 1;
        }
        if !self.cfg.memory {
            self.hide_at = None;
            self.hidden = false;
        }
    }

    pub fn start(&mut self, now: u32) {
        self.phase = Phase::Writing;
        self.fish = 0;
        self.work_ms = 0;
        self.last = now;
        self.hide_at = None;
        self.hidden = false;
    }

    /// The parent picked a lesson: cut a celebration or rest short and write that lesson
    /// (a celebration still empties the fish bar). Starts the session if it was idle.
    pub fn resume(&mut self, now: u32) {
        match self.phase {
            Phase::Idle => self.start(now),
            Phase::Celebrating => {
                self.fish = 0;
                self.phase = Phase::Writing;
            }
            Phase::Break => {
                self.work_ms = 0;
                self.phase = Phase::Writing;
            }
            Phase::Writing => {}
        }
        self.last = now;
    }

    pub fn stop(&mut self) {
        self.phase = Phase::Idle;
    }

    /// Writing time left before the next rest (ms), None when rests are off.
    pub fn remaining_ms(&self) -> Option<u32> {
        (self.cfg.pomo_min > 0).then(|| (self.cfg.pomo_min as u32 * 60_000).saturating_sub(self.work_ms))
    }

    /// The model was fully drawn (start / replay / new lesson).
    pub fn drawn(&mut self, now: u32) {
        self.hidden = false;
        self.hide_at = self.cfg.memory.then(|| now.wrapping_add(self.cfg.memory_ms));
    }

    /// Parent pressed "show the model".
    pub fn reveal(&mut self) {
        self.hidden = false;
        self.hide_at = None;
    }

    /// +1 fish (parent's praise or the button). Only while writing.
    pub fn reward(&mut self, now: u32) -> Option<Event> {
        if self.phase != Phase::Writing {
            return None;
        }
        self.fish += 1;
        if self.fish >= self.cfg.goal {
            return Some(self.celebrate(now));
        }
        Some(Event::Fish(self.fish))
    }

    /// Start Mè's celebration now (also from the web button).
    pub fn celebrate(&mut self, now: u32) -> Event {
        self.phase = Phase::Celebrating;
        self.until = now.wrapping_add(self.cfg.celebrate_ms);
        let clip = CELEBRATE_CLIPS[self.clip_n as usize % CELEBRATE_CLIPS.len()];
        self.clip_n = self.clip_n.wrapping_add(1);
        Event::Celebrate(clip)
    }

    /// Rest now (also from the web button).
    pub fn take_break(&mut self, now: u32) -> Event {
        self.phase = Phase::Break;
        self.until = now.wrapping_add(self.cfg.break_min as u32 * 60_000);
        Event::BreakStart
    }

    pub fn tick(&mut self, now: u32) -> Option<Event> {
        let dt = now.wrapping_sub(self.last);
        self.last = now;
        match self.phase {
            Phase::Idle => None,
            Phase::Writing => {
                self.work_ms = self.work_ms.saturating_add(dt);
                if let Some(t) = self.hide_at {
                    if reached(now, t) {
                        self.hide_at = None;
                        self.hidden = true;
                        return Some(Event::HideModel);
                    }
                }
                if self.cfg.pomo_min > 0 && self.work_ms >= self.cfg.pomo_min as u32 * 60_000 {
                    return Some(self.take_break(now));
                }
                None
            }
            Phase::Celebrating => reached(now, self.until).then(|| {
                self.phase = Phase::Writing;
                self.fish = 0;
                Event::NextLesson
            }),
            Phase::Break => reached(now, self.until).then(|| {
                self.phase = Phase::Writing;
                self.work_ms = 0;
                Event::BreakEnd
            }),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn run(s: &mut Session, from: u32, to: u32) -> Option<(u32, Event)> {
        let mut t = from;
        while t <= to {
            if let Some(e) = s.tick(t) {
                return Some((t, e));
            }
            t += 100;
        }
        None
    }

    #[test]
    fn fish_bar_and_celebration() {
        let mut s = Session::new(Config { goal: 3, pomo_min: 0, ..Config::default() });
        assert_eq!(s.reward(0), None, "no fish before start");
        s.start(0);
        assert_eq!(s.reward(10), Some(Event::Fish(1)));
        assert_eq!(s.reward(20), Some(Event::Fish(2)));
        assert_eq!(s.reward(30), Some(Event::Celebrate("feed")));
        assert_eq!(s.reward(40), None, "no fish while Mè celebrates");
        let (t, e) = run(&mut s, 100, 30_000).expect("celebration ends");
        assert_eq!(e, Event::NextLesson);
        assert!((18_030..18_200).contains(&t), "{t}");
        assert_eq!(s.fish, 0);
        s.reward(t);
        s.reward(t);
        assert_eq!(s.reward(t), Some(Event::Celebrate("jump")), "clips rotate");
    }

    #[test]
    fn pomodoro_rest() {
        let mut s = Session::new(Config { pomo_min: 5, break_min: 1, ..Config::default() });
        s.start(1000);
        let (t, e) = run(&mut s, 1000, 400_000).expect("rest");
        assert_eq!(e, Event::BreakStart);
        assert_eq!(t, 301_000);
        let (t2, e2) = run(&mut s, t + 100, t + 100_000).expect("rest ends");
        assert_eq!(e2, Event::BreakEnd);
        assert_eq!(t2 - t, 60_000);
        assert_eq!(s.remaining_ms(), Some(300_000));
    }

    #[test]
    fn memory_mode_and_wrapping_clock() {
        let now = u32::MAX - 2000; // clock wraps during the wait
        let mut s = Session::new(Config { memory: true, pomo_min: 0, ..Config::default() });
        s.start(now);
        s.drawn(now);
        let (t, e) = run(&mut s, now, now.wrapping_add(4900)).unwrap_or((0, Event::Fish(0)));
        assert_ne!(e, Event::HideModel, "not before 5 s (t {t})");
        let mut hid = false;
        for k in 0..200u32 {
            if s.tick(now.wrapping_add(4900 + k * 10)) == Some(Event::HideModel) {
                assert!(k * 10 + 4900 >= 5000);
                hid = true;
                break;
            }
        }
        assert!(hid && s.hidden);
        s.reveal();
        assert!(!s.hidden);
    }

    #[test]
    fn picking_a_lesson_ends_celebration_and_rest() {
        let mut s = Session::new(Config { goal: 3, pomo_min: 0, ..Config::default() });
        s.resume(0);
        assert_eq!(s.phase, Phase::Writing);
        for _ in 0..3 {
            s.reward(10);
        }
        assert_eq!(s.phase, Phase::Celebrating);
        s.resume(1000);
        assert_eq!((s.phase, s.fish), (Phase::Writing, 0));
        assert_eq!(run(&mut s, 1100, 40_000), None, "no NextLesson after the parent chose");
        s.take_break(50_000);
        s.resume(51_000);
        assert_eq!(s.phase, Phase::Writing);
        assert_eq!(run(&mut s, 51_100, 200_000), None);
    }

    #[test]
    fn config_is_clamped() {
        let c = Config { goal: 20, break_min: 0, ..Config::default() }.sanitized();
        assert_eq!((c.goal, c.break_min), (8, 1));
    }
}
