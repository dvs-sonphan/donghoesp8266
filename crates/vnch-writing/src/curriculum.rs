//! The 6-stage course after the pre-1975 Southern primers (Lớp Đồng Ấu → Lớp Năm):
//! 0 basic strokes, 1 vowels and tones, 2 digits, 3 consonants with first words (3A–3D),
//! 4 digraphs and short phrases. Stage 5 (custom words) is typed by the parent, not listed here.
//!
//! `id` is ASCII (Telex spelling of `text`: aa â, aw ă, ee ê, oo ô, ow ơ, uw ư, dd đ; tones
//! f huyền, s sắc, r hỏi, x ngã, j nặng; space → '_'), unique, used in URLs and progress files.
//! Spelling for the voice comes from `spell`.

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Lesson {
    pub id: &'static str,
    pub stage: u8,
    /// Sub-group within a stage: b'A'..b'D' for stage 3, 0 otherwise.
    pub group: u8,
    /// What gets drawn (input of `compose`): a stroke / tone name or Vietnamese text.
    pub text: &'static str,
    /// Title shown to the parent.
    pub title: &'static str,
    /// Short description of the strokes.
    pub hint: &'static str,
}

pub const STAGE_STROKES: u8 = 0;
pub const STAGE_VOWELS: u8 = 1;
pub const STAGE_DIGITS: u8 = 2;
pub const STAGE_CONSONANTS: u8 = 3;
pub const STAGE_DIGRAPHS: u8 = 4;
pub const STAGE_CUSTOM: u8 = 5;

pub const STAGE_NAMES: [&str; 6] =
    ["Nét cơ bản", "Nguyên âm & Dấu", "Số 0–9", "Phụ âm & Tiếng", "Phụ âm ghép", "Gõ từ tự do"];

const fn l(id: &'static str, stage: u8, group: u8, text: &'static str, title: &'static str, hint: &'static str) -> Lesson {
    Lesson { id, stage, group, text, title, hint }
}
const fn w(id: &'static str, stage: u8, group: u8, text: &'static str) -> Lesson {
    Lesson { id, stage, group, text, title: text, hint: "" }
}

pub static LESSONS: &[Lesson] = &[
    // ---- stage 0: 13 basic strokes ----
    l("S01", 0, 0, "S01", "Nét sổ thẳng", "Đặt bút ở đường kẻ 3, kéo thẳng xuống, dừng đúng đường kẻ 1."),
    l("S02", 0, 0, "S02", "Nét ngang", "Kéo từ trái sang phải."),
    l("S03", 0, 0, "S03", "Nét xiên phải", "Từ trên bên phải kéo xuống dưới bên trái."),
    l("S04", 0, 0, "S04", "Nét xiên trái", "Từ trên bên trái kéo xuống dưới bên phải."),
    l("S05", 0, 0, "S05", "Nét cong hở phải", "Đặt bút dưới đường kẻ 3, vòng ngược chiều kim đồng hồ."),
    l("S06", 0, 0, "S06", "Nét cong hở trái", "Đặt bút dưới đường kẻ 3, vòng xuôi chiều kim đồng hồ."),
    l("S07", 0, 0, "S07", "Nét cong kín", "Đặt bút dưới đường kẻ 3 bên phải, vòng ngược chiều kim đồng hồ, khép kín."),
    l("S08", 0, 0, "S08", "Nét móc xuôi", "Từ giữa ô ly đi lên, cong chạm đường kẻ 3, rồi sổ thẳng xuống."),
    l("S09", 0, 0, "S09", "Nét móc ngược", "Sổ thẳng từ đường kẻ 3, cong ở đáy, hất lên đường kẻ 2."),
    l("S10", 0, 0, "S10", "Nét móc hai đầu", "Móc xuôi nối liền móc ngược."),
    l("S11", 0, 0, "S11", "Nét khuyết trên", "Cao 5 ô ly: đi lên, vòng đỉnh rộng 1 ô ly, sổ thẳng xuống đường kẻ 1."),
    l("S12", 0, 0, "S12", "Nét khuyết dưới", "Sổ thẳng xuống 3 ô ly dưới đường kẻ 1, vòng sang trái, cắt đường kẻ 1, hất lên."),
    l("S13", 0, 0, "S13", "Nét thắt", "Vòng thắt nhỏ ở đỉnh rồi đưa ngang sang phải."),
    // ---- stage 1: vowels, then the 5 tones ----
    l("o", 1, 0, "o", "Chữ o", "Nét cong kín."),
    l("oo", 1, 0, "ô", "Chữ ô", "Chữ o, thêm dấu mũ."),
    l("ow", 1, 0, "ơ", "Chữ ơ", "Chữ o, thêm dấu móc (râu) bên phải."),
    l("a", 1, 0, "a", "Chữ a", "Nét cong kín, nét móc ngược."),
    l("aw", 1, 0, "ă", "Chữ ă", "Chữ a, thêm dấu trăng."),
    l("aa", 1, 0, "â", "Chữ â", "Chữ a, thêm dấu mũ."),
    l("i", 1, 0, "i", "Chữ i", "Nét hất, nét móc ngược, dấu chấm."),
    l("u", 1, 0, "u", "Chữ u", "Nét hất, hai nét móc ngược."),
    l("uw", 1, 0, "ư", "Chữ ư", "Chữ u, thêm dấu móc (râu)."),
    l("e", 1, 0, "e", "Chữ e", "Một nét: vòng nhỏ ở giữa rồi cong hở phải."),
    l("ee", 1, 0, "ê", "Chữ ê", "Chữ e, thêm dấu mũ."),
    l("y", 1, 0, "y", "Chữ y", "Nét hất, nét móc ngược, nét khuyết dưới."),
    l("T_SAC", 1, 0, "T_SAC", "Dấu sắc", "Nét xiên nhỏ, từ trên bên phải xuống."),
    l("T_HUYEN", 1, 0, "T_HUYEN", "Dấu huyền", "Nét xiên nhỏ, từ trên bên trái xuống."),
    l("T_HOI", 1, 0, "T_HOI", "Dấu hỏi", "Nét cong nhỏ như cái móc câu, rồi sổ xuống."),
    l("T_NGA", 1, 0, "T_NGA", "Dấu ngã", "Nét lượn sóng từ trái sang phải."),
    l("T_NANG", 1, 0, "T_NANG", "Dấu nặng", "Chấm tròn dưới chữ."),
    // ---- stage 2: digits, easy → hard ----
    l("1", 2, 0, "1", "Số 1", "Nét xiên lên, nét sổ thẳng."),
    l("7", 2, 0, "7", "Số 7", "Nét ngang, nét xiên xuống."),
    l("4", 2, 0, "4", "Số 4", "Nét xiên, nét ngang, nét sổ thẳng."),
    l("0", 2, 0, "0", "Số 0", "Nét cong kín, bắt đầu từ đỉnh."),
    l("6", 2, 0, "6", "Số 6", "Nét cong trái, vòng kín ở dưới."),
    l("9", 2, 0, "9", "Số 9", "Nét cong kín ở trên, nét cong xuống."),
    l("2", 2, 0, "2", "Số 2", "Nét cong trên, nét xiên, nét ngang."),
    l("3", 2, 0, "3", "Số 3", "Hai nét cong phải nối nhau."),
    l("5", 2, 0, "5", "Số 5", "Nét sổ, nét cong phải, rồi nét ngang trên cùng."),
    l("8", 2, 0, "8", "Số 8", "Một nét: cong trái, cong phải, khép lại."),
    // ---- stage 3A ----
    l("b", 3, b'A', "b", "Chữ b", "Nét khuyết trên, nét móc ngược nối nét thắt."),
    l("m", 3, b'A', "m", "Chữ m", "Hai nét móc xuôi, nét móc hai đầu."),
    l("c", 3, b'A', "c", "Chữ c", "Nét cong hở phải."),
    l("t", 3, b'A', "t", "Chữ t", "Nét hất, nét móc ngược cao 3 ô ly, nét ngang."),
    l("n", 3, b'A', "n", "Chữ n", "Nét móc xuôi, nét móc hai đầu."),
    w("ba", 3, b'A', "ba"),
    w("baf", 3, b'A', "bà"),
    w("bes", 3, b'A', "bé"),
    w("mas", 3, b'A', "má"),
    w("mef", 3, b'A', "mè"),
    w("cas", 3, b'A', "cá"),
    w("coo", 3, b'A', "cô"),
    w("too", 3, b'A', "tô"),
    w("ta", 3, b'A', "ta"),
    w("na", 3, b'A', "na"),
    w("now", 3, b'A', "nơ"),
    // ---- stage 3B ----
    l("d", 3, b'B', "d", "Chữ d", "Nét cong kín, nét móc ngược cao 4 ô ly."),
    l("dd", 3, b'B', "đ", "Chữ đ", "Chữ d, thêm nét ngang."),
    l("p", 3, b'B', "p", "Chữ p", "Nét hất, nét sổ thẳng xuống 2 ô ly, nét móc hai đầu."),
    l("q", 3, b'B', "q", "Chữ q", "Nét cong kín, nét sổ thẳng xuống 2 ô ly."),
    w("da", 3, b'B', "da"),
    w("dee", 3, b'B', "dê"),
    w("ddi", 3, b'B', "đi"),
    w("ddas", 3, b'B', "đá"),
    w("ddor", 3, b'B', "đỏ"),
    w("poo", 3, b'B', "pô"),
    // ---- stage 3C ----
    l("l", 3, b'C', "l", "Chữ l", "Nét khuyết trên, nét móc ngược."),
    l("h", 3, b'C', "h", "Chữ h", "Nét khuyết trên, nét móc hai đầu."),
    l("k", 3, b'C', "k", "Chữ k", "Nét khuyết trên, nét móc hai đầu có vòng thắt."),
    l("g", 3, b'C', "g", "Chữ g", "Nét cong kín, nét khuyết dưới."),
    w("las", 3, b'C', "lá"),
    w("lee", 3, b'C', "lê"),
    w("hoof", 3, b'C', "hồ"),
    w("haf", 3, b'C', "hà"),
    w("ker", 3, b'C', "kẻ"),
    w("kyf", 3, b'C', "kỳ"),
    w("gaf", 3, b'C', "gà"),
    w("goox", 3, b'C', "gỗ"),
    // ---- stage 3D ----
    l("r", 3, b'D', "r", "Chữ r", "Nét hất, nét thắt, nét móc ngược."),
    l("s", 3, b'D', "s", "Chữ s", "Nét hất, nét cong phải có thắt ở đáy."),
    l("v", 3, b'D', "v", "Chữ v", "Nét móc hai đầu, nét thắt."),
    l("x", 3, b'D', "x", "Chữ x", "Nét cong hở trái, nét cong hở phải."),
    w("ra", 3, b'D', "ra"),
    w("roor", 3, b'D', "rổ"),
    w("sa", 3, b'D', "sa"),
    w("ser", 3, b'D', "sẻ"),
    w("vowr", 3, b'D', "vở"),
    w("veef", 3, b'D', "về"),
    w("xe", 3, b'D', "xe"),
    w("xoo", 3, b'D', "xô"),
    // ---- stage 4: digraphs, trigraph, words, phrases ----
    l("ch", 4, 0, "ch", "ch", "Chữ c nối chữ h."),
    l("gh", 4, 0, "gh", "gh", "Chữ g nối chữ h (gờ kép)."),
    l("gi", 4, 0, "gi", "gi", "Chữ g nối chữ i."),
    l("kh", 4, 0, "kh", "kh", "Chữ k nối chữ h."),
    l("ng", 4, 0, "ng", "ng", "Chữ n nối chữ g."),
    l("nh", 4, 0, "nh", "nh", "Chữ n nối chữ h."),
    l("ph", 4, 0, "ph", "ph", "Chữ p nối chữ h."),
    l("qu", 4, 0, "qu", "qu", "Chữ q nối chữ u."),
    l("th", 4, 0, "th", "th", "Chữ t nối chữ h."),
    l("tr", 4, 0, "tr", "tr", "Chữ t nối chữ r."),
    l("ngh", 4, 0, "ngh", "ngh", "Chữ n, chữ g, chữ h (ngờ kép)."),
    w("chos", 4, 0, "chó"),
    w("chus", 4, 0, "chú"),
    w("ghees", 4, 0, "ghế"),
    w("gios", 4, 0, "gió"),
    w("khees", 4, 0, "khế"),
    w("ngur", 4, 0, "ngủ"),
    w("nhaf", 4, 0, "nhà"),
    w("phowr", 4, 0, "phở"),
    w("quee", 4, 0, "quê"),
    w("thor", 4, 0, "thỏ"),
    w("trer", 4, 0, "trẻ"),
    w("nghir", 4, 0, "nghỉ"),
    w("ba_mas", 4, 0, "ba má"),
    w("baf_bees_bes", 4, 0, "bà bế bé"),
    w("bes_vex_Mef", 4, 0, "bé vẽ Mè"),
];

pub fn by_id(id: &str) -> Option<&'static Lesson> {
    LESSONS.iter().find(|l| l.id == id)
}

pub fn stage(stage: u8) -> impl Iterator<Item = &'static Lesson> {
    LESSONS.iter().filter(move |l| l.stage == stage)
}

/// The lesson after `id` (wrapping to the first lesson of the course).
pub fn next(id: &str) -> &'static Lesson {
    let i = LESSONS.iter().position(|l| l.id == id).map_or(0, |i| (i + 1) % LESSONS.len());
    &LESSONS[i]
}
