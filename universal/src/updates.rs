// Only the three browser assets may update. The PC executables and the
// verification key stay in the installed distribution.
use ring::signature::{ED25519, UnparsedPublicKey};
use semver::Version;
use serde_json::{Value, json};
use std::{
    fs,
    path::PathBuf,
    sync::{Arc, Mutex},
    time::{Duration, Instant},
};
const API: &str = "https://api.github.com/repos/ethanfel/Vice-Phone/releases?per_page=100";
const BASE: &str = env!("CARGO_PKG_VERSION");
const MAX: u64 = 512000;
fn verify(bytes: &[u8]) -> Option<Value> {
    if bytes.len() as u64 > MAX {
        return None;
    }
    let (sig, body) = bytes.split_at_checked(64)?;
    UnparsedPublicKey::new(&ED25519, include_bytes!("updates.pub"))
        .verify(body, sig)
        .ok()?;
    let v: Value = serde_json::from_slice(body).ok()?;
    if v["protocol"] != 1
        || !["html", "css", "js"]
            .iter()
            .all(|k| v[*k].as_str().is_some_and(|s| !s.is_empty()))
    {
        return None;
    }
    version(&v)?;
    Some(v)
}
fn version(v: &Value) -> Option<Version> {
    Version::parse(v["version"].as_str()?).ok()
}
fn candidate(list: &Value, dev: bool, current: &Version) -> Option<(Version, String)> {
    list.as_array()?
        .iter()
        .filter_map(|r| {
            if r["draft"] != false {
                return None;
            }
            let tag = r["tag_name"].as_str()?;
            let ver = Version::parse(
                tag.strip_prefix("universal-v")
                    .or_else(|| tag.strip_prefix('v'))?,
            )
            .ok()?;
            if ver <= *current
                || !ver.build.is_empty()
                || (!dev && (r["prerelease"] != false || !ver.pre.is_empty()))
            {
                return None;
            }
            let name = format!("VicePhone-{ver}-universal.web");
            let url =
                format!("https://github.com/ethanfel/Vice-Phone/releases/download/{tag}/{name}");
            r["assets"].as_array()?.iter().find(|a| {
                a["name"] == name
                    && a["state"] == "uploaded"
                    && a["browser_download_url"] == url
                    && a["size"].as_u64().is_some_and(|s| s <= MAX)
            })?;
            Some((ver, url))
        })
        .max_by(|a, b| a.0.cmp(&b.0))
}
fn fetch(url: &str, n: u64) -> Result<Vec<u8>, &'static str> {
    let agent: ureq::Agent = ureq::Agent::config_builder()
        .timeout_global(Some(Duration::from_secs(12)))
        .build()
        .into();
    agent
        .get(url)
        .header("User-Agent", "VicePhone-Universal")
        .call()
        .map_err(|_| "GitHub unavailable. Try again later.")?
        .body_mut()
        .with_config()
        .limit(n)
        .read_to_vec()
        .map_err(|_| "Incomplete GitHub response.")
}
fn download(dev: bool, v: &Version) -> Result<Option<(Value, Vec<u8>)>, &'static str> {
    let list =
        serde_json::from_slice(&fetch(API, 5_000_000)?).map_err(|_| "Invalid release list.")?;
    let Some((ver, url)) = candidate(&list, dev, v) else {
        return Ok(None);
    };
    let bytes = fetch(&url, MAX)?;
    let data = verify(&bytes)
        .filter(|d| version(d) == Some(ver))
        .ok_or("Signature or version check failed. Keeping current version.")?;
    Ok(Some((data, bytes)))
}
pub struct Updates {
    dir: Option<PathBuf>,
    channel: String,
    dev_assets: bool,
    active: Value,
    status: String,
    busy: bool,
    last: Option<Instant>,
    revision: u32,
}
impl Updates {
    pub fn new(dir: Option<PathBuf>) -> Self {
        let channel = dir
            .as_ref()
            .and_then(|d| fs::read_to_string(d.join("Updates.channel")).ok())
            .filter(|s| matches!(s.as_str(), "dev" | "off" | "off-dev"))
            .unwrap_or("release".into());
        let dev_assets = channel == "dev" || channel == "off-dev";
        let channel = if channel == "off-dev" {
            "off".into()
        } else {
            channel
        };
        let mut u = Self {
            dev_assets,
            dir,
            channel,
            active: Value::Null,
            status: String::new(),
            busy: false,
            last: None,
            revision: 1,
        };
        u.load();
        u
    }
    fn load(&mut self) {
        self.active = Value::Null;
        if let Some(dir) = &self.dir {
            for ch in ["release", "dev"] {
                if ch == "dev" && !self.dev_assets {
                    continue;
                }
                let p = dir.join(format!("Universal-{ch}.web"));
                if fs::metadata(&p).is_ok_and(|m| m.len() <= MAX)
                    && let Ok(bytes) = fs::read(p)
                    && let Some(data) = verify(&bytes)
                    && version(&data)
                        .is_some_and(|v| v > self.current() && (ch == "dev" || v.pre.is_empty()))
                {
                    self.active = data;
                }
            }
        }
        self.status = if self.channel == "off" {
            "Automatic checks off."
        } else {
            "Ready to check GitHub."
        }
        .into();
    }
    fn current(&self) -> Version {
        version(&self.active).unwrap_or_else(|| Version::parse(BASE).unwrap())
    }
    pub fn asset(&self, which: &str, fallback: &str) -> String {
        self.active[which].as_str().unwrap_or(fallback).to_owned()
    }
    pub fn info(&self, seen: &mut u32) -> Option<Value> {
        if self.revision == *seen {
            return None;
        }
        *seen = self.revision;
        Some(
            json!({"updates":true,"channel":self.channel,"version":self.current().to_string(),"status":self.status,"busy":self.busy}),
        )
    }
    pub fn check(shared: &Arc<Mutex<Self>>, cmd: &str) {
        let mut u = shared.lock().unwrap();
        if u.busy {
            return;
        }
        if matches!(cmd, "release" | "dev" | "off") && cmd != u.channel {
            u.revision += 1;
            let saved = if cmd == "off" && u.dev_assets {
                "off-dev"
            } else {
                cmd
            };
            if let Some(d) = &u.dir
                && fs::write(d.join("Updates.channel"), saved).is_err()
            {
                u.status = "Cannot save channel on PC.".into();
                return;
            }
            u.channel = cmd.into();
            if cmd == "off" {
                u.status = "Automatic checks off.".into();
                return;
            }
            u.dev_assets = cmd == "dev";
            u.load();
            u.last = None;
        }
        if u.channel == "off"
            || u.dir.is_none()
            || u.last.is_some_and(|t| {
                t.elapsed() < Duration::from_secs(if cmd == "check" { 10 } else { 21600 })
            })
        {
            return;
        }
        u.busy = true;
        u.status = "Checking GitHub…".into();
        u.revision += 1;
        u.last = Some(Instant::now());
        let dev = u.channel == "dev";
        let current = u.current();
        let shared = shared.clone();
        std::thread::spawn(move || {
            let result = download(dev, &current);
            let mut u = shared.lock().unwrap();
            u.busy = false;
            u.revision += 1;
            u.status = match result {
                Err(msg) => {
                    u.last = Instant::now().checked_sub(Duration::from_secs(21300));
                    msg
                }
                Ok(None) => "No newer compatible web update.",
                Ok(Some((data, bytes))) => {
                    let dir = u.dir.as_ref().unwrap();
                    let tmp = dir.join("Universal.web.part");
                    let dest = dir.join(if dev && !version(&data).unwrap().pre.is_empty() {
                        "Universal-dev.web"
                    } else {
                        "Universal-release.web"
                    });
                    if fs::write(&tmp, bytes)
                        .and_then(|_| fs::rename(tmp, dest))
                        .is_ok()
                    {
                        u.active = data;
                        "Verified update ready."
                    } else {
                        "Cannot save update on PC."
                    }
                }
            }
            .into();
        });
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    fn release(ver: &str, pre: bool) -> Value {
        let name = format!("VicePhone-{ver}-universal.web");
        json!({"tag_name":format!("v{ver}"),"prerelease":pre,"draft":false,"assets":[{"name":name,"state":"uploaded","size":333,"browser_download_url":format!("https://github.com/ethanfel/Vice-Phone/releases/download/v{ver}/{name}")}]})
    }
    #[test]
    fn disabled_channel_remembers_last_source() {
        let dir = std::env::temp_dir().join(crate::pair::random().unwrap());
        fs::create_dir(&dir).unwrap();
        for ch in ["dev", "release"] {
            fs::write(dir.join("Updates.channel"), ch).unwrap();
            let u = Arc::new(Mutex::new(Updates::new(Some(dir.clone()))));
            Updates::check(&u, "off");
            let loaded = Updates::new(Some(dir.clone()));
            assert_eq!(loaded.channel, "off");
            assert_eq!(loaded.dev_assets, ch == "dev");
        }
        fs::remove_file(dir.join("Updates.channel")).unwrap();
        fs::remove_dir(dir).unwrap();
    }
    #[test]
    fn channels() {
        let base = Version::parse("0.4.6-dev.1").unwrap();
        let mut list = json!([
            release("0.4.6", false),
            release("0.4.7-dev.3", true),
            release("0.4.7-dev.11", true),
            release("0.4.5", false),
            release("9.0.0", false)
        ]);
        list[4]["assets"][0]["name"] = json!("fake.apk");
        assert_eq!(
            candidate(&list, false, &base).unwrap().0.to_string(),
            "0.4.6"
        );
        assert_eq!(
            candidate(&list, true, &base).unwrap().0.to_string(),
            "0.4.7-dev.11"
        );
        assert!(candidate(&list, true, &Version::parse("0.4.7").unwrap()).is_none());
        assert!(verify(&[0; 100]).is_none());
    }
    #[test]
    #[ignore = "uses the locally signed release asset"]
    fn signature() {
        let mut b = fs::read(format!("dist/VicePhone-{BASE}-universal.web")).unwrap();
        assert_eq!(version(&verify(&b).unwrap()).unwrap().to_string(), BASE);
        b[70] ^= 1;
        assert!(verify(&b).is_none());
    }
}
