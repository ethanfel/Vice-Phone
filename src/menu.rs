// TrueKeys 0.4.4 logs a limited number of glyph updates. Read only new bytes
// for a few seconds after a remote Open. Never block the game thread on this.
use std::{
    fs::File,
    io::{Read, Seek, SeekFrom},
    time::{Duration, Instant},
};

pub struct Menu {
    file: File,
    start: Instant,
    enter: Option<Instant>,
    option: Option<Instant>,
    partial: Vec<u8>,
}
impl Menu {
    pub fn watch(path: &str) -> Option<Self> {
        let mut file = File::open(path).ok()?;
        file.seek(SeekFrom::End(0)).ok()?;
        Some(Self {
            file,
            start: Instant::now(),
            enter: None,
            option: None,
            partial: Vec::new(),
        })
    }
    pub fn poll(watcher: &mut Option<Self>, visible: bool) -> bool {
        let Some(m) = watcher.as_mut() else {
            return false;
        };
        if m.start.elapsed() > Duration::from_secs(6) {
            *watcher = None;
            return false;
        }
        let mut buf = [0u8; 4096];
        let Ok(n) = m.file.read(&mut buf) else {
            *watcher = None;
            return false;
        };
        m.partial.extend_from_slice(&buf[..n]);
        let now = Instant::now();
        if let Some(last) = m.partial.iter().rposition(|b| *b == b'\n') {
            for line in m.partial[..last].split(|b| *b == b'\n') {
                let Ok(s) = std::str::from_utf8(line) else {
                    continue;
                };
                if !s.contains("keycaps: prompt (") {
                    continue;
                }
                if s.contains(" icons [1058] -> ") {
                    m.enter = Some(now)
                }
                if s.contains(" icons [1017] -> ") {
                    m.option = Some(now)
                }
            }
            m.partial.drain(..=last);
        }
        if m.partial.len() > 1024 {
            m.partial.clear()
        }
        let fresh =
            |v: Option<Instant>| v.is_some_and(|t| t.elapsed() < Duration::from_millis(450));
        if visible && fresh(m.enter) && fresh(m.option) {
            *watcher = None;
            return true;
        }
        false
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Write;
    #[test]
    fn only_a_fresh_pair_can_release_the_grid() {
        let path =
            std::env::temp_dir().join(format!("vp-grid-{}", crate::trust::random().unwrap()));
        let mut f = File::create_new(&path).unwrap();
        let enter = "keycaps: prompt (foot) icons [1058] -> [1058]";
        let option = "keycaps: prompt (foot) icons [1017] -> [1017]";
        writeln!(f, "{enter}\n{option}").unwrap();
        let mut w = Menu::watch(path.to_str().unwrap());
        assert!(!Menu::poll(&mut w, true));
        writeln!(f, "{enter}").unwrap();
        assert!(!Menu::poll(&mut w, true));
        write!(f, "{option}").unwrap();
        assert!(!Menu::poll(&mut w, true));
        writeln!(f).unwrap();
        assert!(!Menu::poll(&mut w, false));
        assert!(Menu::poll(&mut w, true));
        assert!(!Menu::poll(&mut w, true));
        drop(f);
        std::fs::remove_file(path).unwrap()
    }
}
