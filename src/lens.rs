// Paired Android only. Camera poses are latest-value data, not button presses.
use crate::Link;
use std::{
    fs,
    path::PathBuf,
    time::{Duration, Instant},
};
#[derive(Default)]
pub struct Lens {
    path: Option<PathBuf>,
    token: u32,
    shot: u32,
    sent: u32,
    frame: u32,
    last: Option<Instant>,
    request: Option<Instant>,
    ask: u32,
}
impl Lens {
    pub fn new() -> Self {
        let path = std::env::var_os("VP_VIEW_DIR")
            .map(PathBuf::from)
            .filter(|p| p.is_absolute() && p.join("ready").is_file());
        Self {
            path,
            ..Default::default()
        }
    }
    pub fn available(&self) -> bool {
        self.path.is_some()
    }
    pub fn input(&mut self, l: &Link, msg: &str) -> bool {
        let mut a = [0i32; 9];
        let mut it = msg.split(',');
        for v in &mut a {
            let Some(n) = it.next().and_then(|s| s.parse::<i32>().ok()) else {
                return false;
            };
            *v = n;
        }
        if it.next().is_some()
            || !(0..=3).contains(&a[0])
            || a[1..7].iter().any(|&v| !(-1000..=1000).contains(&v))
            || a[7] < 0
            || a[8] < 0
        {
            return false;
        }
        if l.get(211) != 1 {
            return true;
        }
        let seq = l.get(212).wrapping_add(2) & !1;
        l.set(212, seq | 1);
        for (i, n) in a[..7].iter().enumerate() {
            l.set(214 + i, *n as u32);
        }
        l.set(213, l.now());
        l.set(212, seq);
        let token = if a[0] == 0 { 0 } else { a[7] as u32 };
        if self.token != token {
            self.stop();
            self.token = token;
        }
        self.shot = a[8] as u32;
        self.last = Some(Instant::now());
        true
    }
    fn stop(&mut self) {
        if self.token != 0 {
            if let Some(dir) = &self.path {
                let _ = fs::remove_file(dir.join("request"));
            }
        }
        self.token = 0;
        self.request = None;
        self.frame = 0;
        self.sent = 0;
        self.ask = 0;
    }
    pub fn status(&self) -> Option<String> {
        if self.token == 0 {
            return None;
        }
        let s = fs::read_to_string(self.path.as_ref()?.join("state")).ok()?;
        let (id, kind) = s.split_once(' ')?;
        (id.parse::<u32>().ok()? == self.token
            && matches!(kind, "choose" | "live" | "ended" | "failed" | "cancelled"))
        .then(|| kind.to_owned())
    }
    pub fn poll(&mut self) -> Option<Vec<u8>> {
        if self.token == 0 {
            return None;
        }
        if self.last?.elapsed() > Duration::from_millis(750) {
            self.stop();
            return None;
        }
        let dir = self.path.as_ref()?;
        if self.ask != self.shot
            || self
                .request
                .is_none_or(|t| t.elapsed() >= Duration::from_millis(300))
        {
            fs::write(dir.join("request"), format!("{} {}", self.token, self.shot)).ok()?;
            self.request = Some(Instant::now());
            self.ask = self.shot;
        }
        for file in ["photo", "frame"] {
            let still = file == "photo";
            if still && (self.shot == 0 || self.sent == self.shot) {
                continue;
            }
            let path = dir.join(file);
            let Ok(size) = fs::metadata(&path).map(|s| s.len()) else {
                continue;
            };
            if size < 14 || size > if still { 4_000_000 } else { 350_000 } {
                continue;
            }
            let Ok(mut buf) = fs::read(path) else {
                continue;
            };
            if buf.len() < 14 || buf.len() > 4_000_000 || buf[12..14] != [255, 216] {
                continue;
            }
            let token = u32::from_be_bytes(buf[4..8].try_into().ok()?);
            let id = u32::from_be_bytes(buf[8..12].try_into().ok()?);
            if token != self.token || id == 0 {
                continue;
            }
            if still {
                if id != self.shot {
                    continue;
                }
                self.sent = id;
            } else {
                if id == self.frame {
                    continue;
                }
                self.frame = id;
            }
            buf[..4].copy_from_slice(if still { b"VPS1" } else { b"VPF1" });
            return Some(buf);
        }
        None
    }
}
impl Drop for Lens {
    fn drop(&mut self) {
        self.stop()
    }
}
#[cfg(all(test, not(windows)))]
mod tests {
    use super::*;
    #[test]
    fn camera_packets() {
        let l = Link::preview();
        l.set(211, 1);
        let mut c = Lens::default();
        for bad in [
            "2,1",
            "1,0,0,0,0,0,0,0,-1",
            "4,0,0,0,0,0,0,0,0",
            "2,-1001,0,0,0,0,0,0,0",
        ] {
            assert!(!c.input(&l, bad));
        }
        let path = std::env::temp_dir().join(format!("vptest-{}", std::process::id()));
        fs::create_dir(&path).unwrap();
        c.path = Some(path.clone());
        assert!(c.input(&l, "2,-700,0,0,0,0,0,77,2"));
        assert_eq!(l.get(215) as i32, -700);
        assert_eq!(l.get(214), 2);
        let mut raw = vec![0u8; 12];
        raw[7] = 76;
        raw[11] = 2;
        raw.extend([255, 216, 255, 217]);
        fs::write(path.join("frame"), &raw).unwrap();
        assert!(c.poll().is_none());
        raw[7] = 77;
        for file in ["frame", "photo"] {
            fs::write(path.join(file), &raw).unwrap();
        }
        assert_eq!(&c.poll().unwrap()[..4], b"VPS1");
        assert_eq!(&c.poll().unwrap()[..4], b"VPF1");
        assert!(c.poll().is_none());
        assert!(c.input(&l, "0,0,0,0,0,0,0,0,0"));
        assert!(!path.join("request").exists());
        assert_eq!(l.get(214), 0);
        fs::remove_dir_all(path).unwrap();
    }
}
