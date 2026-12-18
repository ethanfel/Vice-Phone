// The QR contains only the address. A code is valid for one enrollment,
// while the game overlay is visible. Never reuse the Android pairing file.
use std::{fs, io::Write, path::PathBuf};
pub fn random() -> Option<String> {
    let mut b = [0u8; 32];
    getrandom::fill(&mut b).ok()?;
    Some(hex::encode(b))
}
pub struct Pairing {
    pub pin: u32,
    key: String,
    path: Option<PathBuf>,
    pub open: bool,
    attempts: u8,
}
impl Pairing {
    pub fn new(path: Option<PathBuf>) -> Option<Self> {
        let saved = path
            .as_ref()
            .and_then(|p| fs::read_to_string(p).ok())
            .filter(|s| s.len() == 64 && s.bytes().all(|c| c.is_ascii_hexdigit()));
        let mut bytes = [0; 4];
        getrandom::fill(&mut bytes).ok()?;
        Some(Self {
            pin: u32::from_le_bytes(bytes) % 90_000_000 + 10_000_000,
            open: saved.is_none(),
            key: match saved {
                Some(s) => s,
                None => random()?,
            },
            path,
            attempts: 5,
        })
    }
    pub fn authorize(&mut self, auth: &str) -> Result<Option<(String, bool)>, &'static str> {
        if let Some(key) = auth.strip_prefix("resume:") {
            if !self.open && key == self.key {
                return Ok(None);
            }
            return Err("expired");
        }
        let remember = auth.starts_with("save:");
        let pin = auth
            .strip_prefix("save:")
            .or_else(|| auth.strip_prefix("once:"))
            .ok_or("invalid")?;
        if !self.open {
            return Err("paired");
        }
        if self.attempts == 0 {
            return Err("locked");
        }
        if pin != self.pin.to_string() {
            self.attempts -= 1;
            return Err(if self.attempts == 0 {
                "locked"
            } else {
                "wrong"
            });
        }
        let saved = remember
            && self.path.as_ref().is_some_and(|p| {
                let mut opts = fs::OpenOptions::new();
                opts.write(true).create_new(true);
                #[cfg(unix)]
                {
                    use std::os::unix::fs::OpenOptionsExt;
                    opts.mode(0o600);
                }
                let Ok(mut f) = opts.open(p) else {
                    return false;
                };
                if f.write_all(self.key.as_bytes()).is_err() {
                    drop(f);
                    let _ = fs::remove_file(p);
                    return false;
                }
                true
            });
        self.open = false;
        Ok(Some((self.key.clone(), saved)))
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn one_use_and_budget() {
        let mut p = Pairing::new(None).unwrap();
        let code = format!("once:{}", p.pin);
        assert!(p.authorize("resume:").is_err());
        let (key, saved) = p.authorize(&code).unwrap().unwrap();
        assert!(!saved);
        assert!(p.authorize(&code).is_err());
        assert_eq!(p.authorize(&format!("resume:{key}")), Ok(None));
        let mut q = Pairing::new(None).unwrap();
        for _ in 0..5 {
            assert!(q.authorize("once:00000000").is_err())
        }
        assert_eq!(q.authorize(&format!("save:{}", q.pin)), Err("locked"));
    }
    #[test]
    fn remember_and_revoke() {
        let path = std::env::temp_dir().join(random().unwrap());
        let mut p = Pairing::new(Some(path.clone())).unwrap();
        let (key, saved) = p.authorize(&format!("save:{}", p.pin)).unwrap().unwrap();
        assert!(saved);
        let auth = format!("resume:{key}");
        let mut q = Pairing::new(Some(path.clone())).unwrap();
        assert_eq!(q.authorize(&auth), Ok(None));
        fs::remove_file(&path).unwrap();
        assert!(Pairing::new(Some(path)).unwrap().authorize(&auth).is_err());
    }
}
