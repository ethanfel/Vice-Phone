// The script thread is the only writer of slots 0..15 and 23..63.
// Slot 2 is odd during a telemetry update. Slot 18 commits one phone command.
use serde_json::{Value, json};
use std::sync::atomic::{AtomicU32, Ordering::SeqCst};
#[cfg(windows)]
use windows_sys::Win32::{
    Foundation::CloseHandle,
    System::{Memory::*, SystemInformation::GetTickCount, Threading::*},
};

// Same layout as plugin.cpp. Conversation order follows 5,280 message IDs.
const LEGACY: usize = 256 + 5280 + 4096;
const N: usize = LEGACY + 256 * 3;
type Cells = [AtomicU32; N];
pub struct Link {
    #[cfg(windows)]
    view: usize,
    #[cfg(windows)]
    words: usize,
    #[cfg(windows)]
    owner: usize,
    #[cfg(not(windows))]
    mock: Cells,
    #[cfg(not(windows))]
    start: std::time::Instant,
}
#[cfg(windows)]
impl Link {
    pub fn open(name: &str, pid: u32) -> Option<Self> {
        if !name.starts_with(&format!("Local\\VicePhone-{pid}-")) || name.contains('\0') {
            return None;
        }
        let name: Vec<u16> = name.encode_utf16().chain([0]).collect();
        // Map the fixed-size page created by the plugin. The view and game process
        // handle live until this short-lived process exits. No game memory access.
        unsafe {
            let process = OpenProcess(PROCESS_SYNCHRONIZE, 0, pid);
            if process.is_null() {
                return None;
            }
            let mapping = OpenFileMappingW(FILE_MAP_ALL_ACCESS, 0, name.as_ptr());
            if mapping.is_null() {
                return None;
            }
            // A PC already running the previous .asi can still reconnect for
            // notifications until the player next starts the game.
            let mut words = N;
            let mut p = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, size_of::<Cells>()).Value;
            if p.is_null() {
                words = LEGACY;
                p = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, words * 4).Value;
            }
            if p.is_null() {
                words = 1024;
                p = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, words * 4).Value;
            }
            CloseHandle(mapping);
            if p.is_null() {
                return None;
            }
            let s = Self {
                view: p as usize,
                words,
                owner: process as usize,
            };
            (s.get(0) == 0x31504856 && s.get(15) == 1794606036).then_some(s)
        }
    }
    fn words(&self) -> &[AtomicU32] {
        // The aligned view has one owner for the life of this process.
        unsafe { std::slice::from_raw_parts(self.view as *const AtomicU32, self.words) }
    }
    pub fn ended(&self) -> bool {
        self.get(1) != 0 || unsafe { WaitForSingleObject(self.owner as _, 0) != 258 }
    }
    pub fn now(&self) -> u32 {
        unsafe { GetTickCount() }
    }
}

#[cfg(not(windows))]
impl Link {
    pub fn preview() -> Self {
        let link = Self {
            mock: [const { AtomicU32::new(0) }; N],
            start: std::time::Instant::now(),
        };
        for (i, w) in [
            18,
            42,
            1 | 2 | 8 | 32 | 64,
            180f32.to_bits(),
            45f32.to_bits(),
            317f32.to_bits(),
            18.6f32.to_bits(),
            930f32.to_bits(),
            1390f32.to_bits(),
        ]
        .into_iter()
        .enumerate()
        {
            link.set(i + 3, w)
        }
        link
    }
    fn words(&self) -> &[AtomicU32] {
        &self.mock
    }
    pub fn now(&self) -> u32 {
        self.start.elapsed().as_millis() as u32
    }
    pub fn ended(&self) -> bool {
        false
    }
}
impl Link {
    pub fn reader_capable(&self) -> bool {
        (self.words().len() >= LEGACY && self.get(204) == 2) || self.has_ui()
    }
    pub fn has_ui(&self) -> bool {
        self.words().len() == N && self.get(204) == 3
    }
    pub fn get(&self, idx: usize) -> u32 {
        self.words()[idx].load(SeqCst)
    }
    pub fn set(&self, idx: usize, v: u32) {
        self.words()[idx].store(v, SeqCst)
    }
    pub fn post(&self, id: u32) -> Option<u32> {
        self.post_checked(id, 0)
    }
    pub fn post_checked(&self, id: u32, thread: u32) -> Option<u32> {
        if thread != 0
            && (!self.has_ui()
                || self.get(225) != thread
                || self.get(224) != if id == 7 { 0xe6d50fcc } else { 0x85aaee7d }
                || !matches!(id, 2 | 3 | 6 | 7))
        {
            return None;
        }
        if !self.fresh() || self.get(5) & 13 != 13 || self.get(18) != self.get(12) {
            return None;
        }
        let req = self.get(18).wrapping_add(1);
        if self.has_ui() {
            self.set(255, thread);
        }
        self.set(16, id);
        self.set(17, self.now());
        self.set(18, req);
        Some(req)
    }
    fn fresh(&self) -> bool {
        !cfg!(windows) || (self.get(2) > 0 && self.now().wrapping_sub(self.get(14)) < 1200)
    }
    pub fn snapshot(&self) -> Option<Value> {
        self.snapshot_for(false)
    }
    pub fn snapshot_for(&self, reader: bool) -> Option<Value> {
        let seq = self.get(2);
        if seq & 1 != 0 {
            return None;
        }
        if !self.fresh() {
            return Some(json!({"live":false}));
        }
        let flag = |n: u32| self.get(5) & n != 0;
        let f = |i| f32::from_bits(self.get(i));
        let mut v = json!({
            "live":true,"preview":cfg!(not(windows)),
            "time": (self.get(3)<24 && self.get(4)<60).then(||format!("{:02}:{:02}",self.get(3),self.get(4))),
            "pos":flag(1).then(||[f(6),f(7)]),"heading":f(8),"speed":f(9),
            "waypoint":flag(2).then(||[f(10),f(11)]),"vehicle":flag(32),"phone":flag(64).then(||flag(16)),
            "controls":flag(4),"focus":flag(8),"ack":self.get(12),"result":self.get(13),
            "menuControls":self.get(23)>=1,"screenFeedback":self.get(23)==2,
            "grid":match self.get(24) {1=>Some(false),2=>Some(true),_=>None},
            "call":match self.get(25) {1=>Some("idle"),2=>Some("ringing"),3=>Some("connected"),_=>None},
            "viseHome":match self.get(26) {1=>Some(false),2=>Some(true),_=>None},
            "gridAvailable":self.get(61)==1,
            "uiBusy":self.has_ui() && self.get(209)!=0,
            "uiWatch":self.has_ui() && self.get(210)!=0
        });
        let n = self.get(27) as usize;
        let selected = self.get(28) as usize;
        if v["phone"] == true
            && v["grid"] == true
            && v["viseHome"] == true
            && (1..=16).contains(&n)
            && (1..=n).contains(&selected)
        {
            let tiles: Vec<_> = (0..n)
                .map(|i| format!("{:08x}{:08x}", self.get(29 + i), self.get(45 + i)))
                .collect();
            v["tiles"] = json!(tiles);
            v["selected"] = json!(selected - 1);
            v["enabledTiles"] = json!(self.get(62) & 0xffff);
            v["unreadTiles"] = json!(self.get(63) & 0xffff);
            v["gridReady"] = json!(true);
        }
        if self.has_ui() && v["phone"] == true {
            let depth = self.get(223);
            if (1..=16).contains(&depth) {
                v["phoneDepth"] = json!(depth);
            }
            // Only a paired, encrypted WhatUp reader receives conversation IDs.
            if reader && depth > 1 && v["grid"] == false && self.get(225) != 0 {
                let key = format!("{:08x}", self.get(225));
                let count = self.get(226) as usize;
                match self.get(224) {
                    0x85aaee7d if (1..=28).contains(&count) => {
                        let rows: Vec<_> = (0..count)
                            .map(|i| format!("{:08x}", self.get(227 + i)))
                            .collect();
                        if rows.contains(&key) {
                            v["chat"] = json!({"page":"list", "key":key, "rows":rows});
                        }
                    }
                    0xe6d50fcc => v["chat"] = json!({"page":"thread","key":key}),
                    _ => {}
                }
            }
        }
        (seq == self.get(2)).then_some(v)
    }
}

#[cfg(all(test, not(windows)))]
mod tests {
    use super::*;

    #[test]
    fn chat_controls_need_the_live_highlight() {
        let link = Link::preview();
        for (i, v) in [
            (204, 3),
            (5, 93),
            (24, 1),
            (223, 2),
            (224, 0x85aaee7d),
            (225, 42),
            (226, 2),
            (227, 41),
            (228, 42),
        ] {
            link.set(i, v);
        }
        assert!(link.snapshot().unwrap().get("chat").is_none());
        assert_eq!(link.snapshot_for(true).unwrap()["chat"]["key"], "0000002a");
        assert_eq!(link.post_checked(6, 41), None);
        assert_eq!(link.post_checked(7, 42), None);
        assert_eq!(link.post_checked(6, 42), Some(1));
        assert_eq!(link.get(255), 42);
        link.set(12, 1);
        link.set(224, 0xe6d50fcc);
        assert_eq!(link.snapshot_for(true).unwrap()["chat"]["page"], "thread");
        assert_eq!(link.post_checked(6, 42), None);
        assert_eq!(link.post_checked(7, 42), Some(2));
        link.set(12, 2);
        assert_eq!(link.post(2), Some(3));
        assert_eq!(link.get(255), 0);
    }
    #[test]
    fn vise_feedback_is_optional_and_bounded() {
        let link = Link::preview();
        let old = link.snapshot().unwrap();
        assert!(old["call"].is_null() && old["viseHome"].is_null());
        link.set(5, 64 | 16);
        for (i, v) in [
            (24, 2),
            (25, 2),
            (26, 2),
            (27, 2),
            (28, 2),
            (29, 0xdeadbeef),
            (45, 42),
            (62, 3),
            (63, 2),
        ] {
            link.set(i, v);
        }
        let live = link.snapshot().unwrap();
        assert_eq!(live["call"], "ringing");
        assert_eq!(live["selected"], 1);
        assert_eq!(live["tiles"][0], "deadbeef0000002a");
        assert_eq!(live["enabledTiles"], 3);
        assert_eq!(live["unreadTiles"], 2);
        link.set(25, 3);
        link.set(28, 3);
        assert_eq!(link.snapshot().unwrap()["call"], "connected");
        assert!(link.snapshot().unwrap().get("tiles").is_none());
        link.set(27, 17);
        assert!(link.snapshot().unwrap().get("selected").is_none());
        link.set(27, 16);
        link.set(5, 64);
        assert!(link.snapshot().unwrap().get("tiles").is_none());
    }
}
