// Android uses the manual QR once. Neither the scanned token nor the saved
// device key travels over the socket. Browser sessions retain their old protocol.
use aes_gcm::{Aes256Gcm, KeyInit, Nonce, aead::Aead};
use hmac::{Hmac, Mac};
use sha2::Sha256;
use std::{
    fs,
    io::{self, Write},
    path::PathBuf,
    sync::Mutex,
};

type Key = [u8; 32];

fn mac(secret: &[u8], text: &str) -> Hmac<Sha256> {
    let mut m = <Hmac<Sha256> as Mac>::new_from_slice(secret).expect("HMAC key");
    m.update(b"vice-phone/1/");
    m.update(text.as_bytes());
    m
}
fn derive(secret: &[u8], text: &str) -> Key {
    mac(secret, text).finalize().into_bytes().into()
}
pub fn random() -> Option<String> {
    let mut bytes = [0u8; 16];
    getrandom::fill(&mut bytes).ok()?;
    Some(hex::encode(bytes))
}

pub struct Trust {
    path: Option<PathBuf>,
    saved: Mutex<Option<Key>>,
}
impl Trust {
    pub fn load(path: Option<PathBuf>) -> Self {
        let saved = path
            .as_ref()
            .and_then(|p| fs::read(p).ok())
            .and_then(|v| v.try_into().ok());
        Self {
            path,
            saved: Mutex::new(saved),
        }
    }
    pub fn known(&self) -> bool {
        self.saved.lock().unwrap().is_some()
    }
    pub fn beacon(&self, addr: &str) -> Option<String> {
        let k = self.saved.lock().unwrap();
        Some(format!(
            "VP1 {}",
            hex::encode(derive(k.as_ref()?, &format!("discover/{addr}")))
        ))
    }
    pub fn save(&self, key: Key) -> io::Result<()> {
        let path = self
            .path
            .as_ref()
            .ok_or_else(|| io::Error::other("no pairing storage"))?;
        let temp = path.with_extension(format!("{}.tmp", std::process::id()));
        let mut opts = fs::OpenOptions::new();
        opts.write(true).create_new(true);
        #[cfg(unix)]
        {
            use std::os::unix::fs::OpenOptionsExt;
            opts.mode(0o600);
        }
        let mut f = opts.open(&temp)?;
        let result = f.write_all(&key).and_then(|_| f.sync_all());
        drop(f);
        if let Err(e) = result.and_then(|_| fs::rename(&temp, path)) {
            let _ = fs::remove_file(temp);
            return Err(e);
        }
        *self.saved.lock().unwrap() = Some(key);
        Ok(())
    }
    pub fn start(&self, hello: &str, qr: Option<&str>) -> Option<Handshake> {
        let (mode, client) = hello.split_once(':')?;
        if client.len() != 32 || !client.bytes().all(|b| b.is_ascii_hexdigit()) {
            return None;
        }
        let secret = match mode {
            "add" => hex::decode(qr?).ok()?,
            "resume" => self.saved.lock().unwrap().as_ref()?.to_vec(),
            _ => return None,
        };
        let challenge = random()?;
        let id = format!("{mode}/{client}/{challenge}");
        let proof = hex::encode(derive(&secret, &format!("pc/{id}")));
        let channel = Channel {
            tx: Cipher::new(derive(&secret, &format!("down/{id}"))),
            rx: Cipher::new(derive(&secret, &format!("up/{id}"))),
        };
        Some(Handshake {
            hello: serde_json::json!({"challenge":challenge,"proof":proof}).to_string(),
            expected: mac(&secret, &format!("phone/{id}")),
            enrollment: (mode == "add").then(|| derive(&secret, &format!("remember/{id}"))),
            channel,
        })
    }
}
pub struct Handshake {
    pub hello: String,
    expected: Hmac<Sha256>,
    enrollment: Option<Key>,
    channel: Channel,
}
impl Handshake {
    pub fn finish(self, reply: &str) -> Option<(Channel, Option<Key>)> {
        self.expected
            .verify_slice(&hex::decode(reply.strip_prefix("confirm:")?).ok()?)
            .ok()?;
        Some((self.channel, self.enrollment))
    }
}
pub struct Channel {
    pub tx: Cipher,
    pub rx: Cipher,
}
pub struct Cipher {
    engine: Aes256Gcm,
    count: u64,
}
impl Cipher {
    fn new(key: Key) -> Self {
        Self {
            engine: Aes256Gcm::new((&key).into()),
            count: 0,
        }
    }
    fn nonce(&mut self) -> Option<[u8; 12]> {
        let mut n = [0; 12];
        n[4..].copy_from_slice(&self.count.to_be_bytes());
        self.count = self.count.checked_add(1)?;
        Some(n)
    }
    pub fn seal(&mut self, data: &str) -> Option<Vec<u8>> {
        self.seal_bytes(data.as_bytes())
    }
    pub fn seal_bytes(&mut self,data:&[u8])->Option<Vec<u8>> {
        let n = self.nonce()?;
        self.engine
            .encrypt(Nonce::from_slice(&n), data)
            .ok()
    }
    pub fn open(&mut self, data: &[u8]) -> Option<String> {
        let n = self.nonce()?;
        String::from_utf8(self.engine.decrypt(Nonce::from_slice(&n), data).ok()?).ok()
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn handshake(t: &Trust, mode: &str, key: &[u8], qr: Option<&str>) -> (Handshake, String) {
        let client = random().unwrap();
        let h = t.start(&format!("{mode}:{client}"), qr).unwrap();
        let v: serde_json::Value = serde_json::from_str(&h.hello).unwrap();
        let id = format!("{mode}/{client}/{}", v["challenge"].as_str().unwrap());
        let signed = hex::encode(derive(key, &format!("phone/{id}")));
        (h, format!("confirm:{signed}"))
    }
    #[test]
    fn pair_relaunch_replay_and_replacement() {
        let path = std::env::temp_dir().join(format!("vice-{}", random().unwrap()));
        let t = Trust::load(Some(path.clone()));
        let q = random().unwrap();
        let (h, sig) = handshake(&t, "add", &hex::decode(&q).unwrap(), Some(&q));
        let (_, key) = h.finish(&sig).unwrap();
        let key = key.unwrap();
        t.save(key).unwrap();
        let t = Trust::load(Some(path.clone()));
        assert!(t.start(&format!("add:{q}"), None).is_none());
        let (h, resume) = handshake(&t, "resume", &key, None);
        assert!(h.finish(&resume).unwrap().1.is_none());
        let (h, _) = handshake(&t, "resume", &key, None);
        assert!(h.finish(&resume).is_none());
        t.save([9; 32]).unwrap();
        let (h, bad) = handshake(&Trust::load(Some(path.clone())), "resume", &key, None);
        assert!(h.finish(&bad).is_none());
        fs::remove_file(path).unwrap();
    }
    #[test]
    fn sealed_roundtrip() {
        let mut tx = Cipher::new([1; 32]);
        let mut rx = Cipher::new([1; 32]);
        let bytes = tx.seal("hello").unwrap();
        assert_eq!(rx.open(&bytes).unwrap(), "hello");
        assert!(rx.open(&bytes).is_none());
        assert!(Cipher::new([3; 32]).open(&bytes).is_none());
    }
}
