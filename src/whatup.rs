// Private WhatUp transport. The local catalogs never leave this machine.
// Send only rows present on the active phone over the paired Android channel.
use crate::Link;
use serde_json::{Value, json};
use std::collections::{HashMap, VecDeque};

const START: usize = 256;
const CAP: usize = 5280;
const MAX_PACKET: usize = 3900;

#[derive(Default)]
struct Ui {
    threads: HashMap<u32, (u32, bool)>,
    details: HashMap<u32, (u32, u32)>,
    reminders: Option<Vec<(u32, u32)>>,
}
impl Ui {
    fn read(link: &Link) -> Option<Self> {
        if !link.has_ui() {
            return Some(Self::default());
        }
        let mut ui = Self::default();
        let mut base = START + CAP + 4096;
        for (slot, limit) in [(205, 96), (206, 128), (207, 32)] {
            let n = link.get(slot) as usize;
            if n > limit {
                return None;
            }
            if slot == 207 && link.get(208) == 1 {
                ui.reminders = Some(Vec::new());
            }
            for i in 0..n {
                let at = base + 3 * i;
                let (id, label, info) = (link.get(at), link.get(at + 1), link.get(at + 2));
                match slot {
                    205 => {
                        ui.threads.insert(id, (label, info == 1));
                    }
                    206 => {
                        ui.details.insert(id, (label, info));
                    }
                    _ => {
                        if let Some(items) = ui.reminders.as_mut() {
                            items.push((label, info));
                        }
                    }
                }
            }
            base += limit * 3;
        }
        Some(ui)
    }
}
pub struct Feed {
    ui: Ui,
    labels: HashMap<String, String>,
    index: Value,
    session: u32,
    last: u32,
    reader: bool,
    revision: u32,
    owner: u32,
    pending: VecDeque<Value>,
}

fn read_local(name: &str) -> Option<Vec<u8>> {
    let path = std::env::current_exe().ok()?.with_file_name(name);
    if std::fs::metadata(&path).ok()?.len() > 6_000_000 {
        return None;
    }
    std::fs::read(path).ok()
}
fn short(s: &str, limit: usize) -> String {
    let mut out = String::new();
    for c in s.chars() {
        if out.len() + c.len_utf8() > limit {
            out.push('…');
            break;
        }
        out.push(if c.is_control() { ' ' } else { c });
    }
    out
}
struct Line {
    thread: String,
    title: String,
    speaker: String,
    mine: bool,
    text: String,
    place: Option<Value>,
}
impl Feed {
    pub fn enable(link: &Link, reader: bool) -> Self {
        let session = link.get(193).wrapping_add(1).max(1);
        let labels = read_local("WhatUp.local.json")
            .and_then(|b| serde_json::from_slice(&b).ok())
            .unwrap_or_default();
        let index = read_local("WhatUp.contacts.json")
            .and_then(|b| serde_json::from_slice(&b).ok())
            .unwrap_or(Value::Null);
        link.set(192, session);
        Self {
            ui: Ui::default(),
            labels,
            index,
            session,
            last: 0,
            reader,
            revision: 0,
            owner: 0,
            pending: VecDeque::new(),
        }
    }
    pub fn pause(&mut self) {
        self.pending.clear();
        self.revision = 0;
        self.owner = 0;
        self.ui = Ui::default();
    }
    fn label(&self, hash: u32) -> Option<&str> {
        if hash == 0 {
            return None;
        }
        self.labels
            .get(&format!("{hash:08x}"))
            .map(|s| s.trim())
            .filter(|s| !s.is_empty() && !s.contains('~') && !s.contains("%s") && !s.contains("%d"))
    }
    fn line(&self, id: u32, owner: u32) -> Option<Line> {
        let key = format!("{id:08x}");
        let record = &self.index["messages"][&key];
        let thread = record[0].as_str().unwrap_or("");
        let label = record[1].as_str().unwrap_or(&key);
        let text = self
            .labels
            .get(label)
            .or_else(|| self.labels.get(&key))
            .map(String::as_str)
            .filter(|s| !s.trim().is_empty())
            .unwrap_or(if self.reader {
                "Message unavailable"
            } else {
                "New entry in WhatUp"
            });
        let sender = record[2].as_str().unwrap_or("");
        let who = format!("{owner:08x}");
        let participants = self.index["threads"][thread]
            .as_array()
            .map(Vec::as_slice)
            .unwrap_or_default();
        if self.reader
            && (owner == 0 || thread.len() != 8 || !participants.iter().any(|k| k == &who))
        {
            return None;
        }
        let name = |k: &str| {
            self.index["people"][k]
                .as_str()
                .filter(|s| !s.trim().is_empty())
                .unwrap_or("Unknown contact")
        };
        let (live_sender, kind) = self.ui.details.get(&id).copied().unwrap_or_default();
        let (live_name, unread) = u32::from_str_radix(thread, 16)
            .ok()
            .and_then(|k| self.ui.threads.get(&k))
            .copied()
            .unwrap_or_default();
        let speaker = if let Some(value) = self.label(live_sender).filter(|s| s.len() <= 72) {
            value
        } else if participants.iter().any(|k| k == sender) {
            name(sender)
        } else {
            "Unknown contact"
        };
        let peers: Vec<_> = participants
            .iter()
            .filter_map(Value::as_str)
            .filter(|&k| k != who)
            .map(name)
            .collect();
        let title = if let Some(title) = self.label(live_name).filter(|s| s.len() <= 120) {
            title.to_owned()
        } else if peers.is_empty() {
            "WhatUp".to_owned()
        } else {
            peers.join(", ")
        };
        let card = &self.index["places"][&key];
        let place = card[0]
            .as_str()
            .and_then(|label| self.labels.get(label))
            .filter(|name| !name.trim().is_empty())
            .map(|name| {
                json!({"place":short(name,112),"symbol":match card[1].as_str(){
                Some("jetty") => "jetty", Some("trailer") => "trailer", _ => "pin"}})
            });
        let mut place = place;
        if place.is_none() && kind & 3 != 0 {
            place = Some(json!({"attachment":if kind&2!=0{"post"}else{"card"}}));
        }
        if unread {
            place.get_or_insert_with(|| json!({}))["unread"] = json!(true);
        }
        Some(Line {
            place,
            thread: thread.to_owned(),
            title: short(&title, 120),
            speaker: short(speaker, 72),
            mine: sender == who,
            text: short(text, 1024),
        })
    }
    fn snapshot(&mut self, revision: u32, owner: u32, ids: &[u32], order: &[u32]) {
        self.owner = owner;
        self.revision = revision;
        self.pending.clear();
        let who = format!("{owner:08x}");
        let mut rows: Vec<_> = ids.iter().filter_map(|&id| self.line(id, owner)).collect();
        let ranks: HashMap<_, _> = order
            .iter()
            .enumerate()
            .map(|(i, id)| (format!("{id:08x}"), i))
            .collect();
        // Sort threads, never their messages. The slot order is the conversation order.
        rows.sort_by_key(|r| ranks.get(&r.thread).copied().unwrap_or(usize::MAX));
        let mut batch = Vec::new();
        let mut bytes = 0;
        let mut part = 0;
        let make = |part: usize, done: bool, batch: Vec<Value>| {
            json!({"whatUpBook":revision,"part":part,
            "done":done,"owner":who,"rows":batch})
        };
        // Reminders are part of the same authenticated, atomic revision.
        // Never send the full label dictionary or guess format parameters.
        if let Some(reminders) = &self.ui.reminders {
            let cards: Vec<_> = reminders
                .iter()
                .map(|&(title, body)| {
                    json!([
                        short(self.label(title).unwrap_or("Reminder"), 96),
                        short(self.label(body).unwrap_or("Open in game for details"), 200)
                    ])
                })
                .collect();
            // An empty array positively clears a previously populated inbox.
            let empty = cards.is_empty().then_some(&[][..]);
            for values in cards.chunks(4).chain(empty) {
                let mut packet = make(part, false, vec![]);
                packet["reminders"] = json!(values);
                self.pending.push_back(packet);
                part += 1;
            }
        }
        for r in rows {
            let mut item = json!([r.thread, r.title, r.speaker, r.mine, r.text]);
            // Older phones read just the five text fields.
            if let Some(place) = r.place {
                if let Some(parts) = item.as_array_mut() {
                    parts.push(place);
                }
            }
            let size = item.to_string().len() + 1;
            if bytes + size > MAX_PACKET - 128 {
                self.pending
                    .push_back(make(part, false, std::mem::take(&mut batch)));
                part += 1;
                bytes = 0;
            }
            bytes += size;
            batch.push(item);
        }
        self.pending.push_back(make(part, true, batch));
    }
    pub fn poll(&mut self, link: &Link) -> Option<Value> {
        let seq = link.get(2);
        if seq & 1 != 0 || link.get(193) != self.session {
            return None;
        }
        let serial = link.get(194);
        let n = link.get(195) as usize;
        let fresh = serial != 0 && serial != self.last && (1..=4).contains(&n);
        let events: Vec<_> = if fresh {
            (0..n).map(|i| link.get(196 + i)).collect()
        } else {
            vec![]
        };
        let revision = link.get(200);
        let owner = link.get(201);
        let changed = self.reader && (revision != self.revision || owner != self.owner);
        let mut ids = Vec::new();
        let mut order = Vec::new();
        if changed && revision != 0 {
            let count = link.get(202) as usize;
            let threads = link.get(203) as usize;
            if count > CAP || threads > 4096 {
                return None;
            }
            ids.extend((0..count).map(|i| link.get(START + i)));
            order.extend((0..threads).map(|i| link.get(START + CAP + i)));
        }
        let ui = if changed && revision != 0 {
            Ui::read(link)?
        } else {
            Ui::default()
        };
        if link.get(2) != seq {
            return None;
        }
        if changed {
            self.ui = ui;
            self.snapshot(revision, owner, &ids, &order);
        }
        if fresh && !events.contains(&0) {
            self.last = serial;
            let mut lines = vec![];
            let mut names = vec![];
            let mut threads = vec![];
            for id in events {
                let Some(row) = self.line(id, owner) else {
                    continue;
                };
                if row.mine {
                    continue;
                }
                lines.push(short(&row.text, 610));
                names.push(row.speaker);
                threads.push(row.thread);
            }
            if !lines.is_empty() {
                let mut packet = json!({"whatUpEvent":serial,"lines":lines,"names":names,"threads":threads,"owner":format!("{owner:08x}")});
                if packet.to_string().len() > MAX_PACKET {
                    packet["lines"] =
                        json!(lines.iter().map(|s| short(s, 285)).collect::<Vec<_>>());
                }
                return Some(packet);
            }
        }
        self.pending.pop_front()
    }
}
#[cfg(all(test, not(windows)))]
mod tests {
    use super::*;
    #[test]
    fn only_ready_fresh_batches() {
        let l = Link::preview();
        let mut f = Feed::enable(&l, false);
        f.labels.insert("0000000a".into(), "Example".into());
        f.labels.insert("0000000c".into(), "💬".repeat(900));
        l.set(194, 1);
        l.set(195, 2);
        l.set(196, 10);
        l.set(197, 11);
        assert!(f.poll(&l).is_none());
        l.set(193, f.session);
        l.set(2, 3);
        assert!(f.poll(&l).is_none());
        l.set(2, 4);
        let event = f.poll(&l).unwrap();
        assert_eq!(event["lines"], json!(["Example", "New entry in WhatUp"]));
        assert!(f.poll(&l).is_none());
        l.set(194, 2);
        l.set(195, 5);
        assert!(f.poll(&l).is_none());
        l.set(195, 4);
        for i in 0..4 {
            l.set(196 + i, 12);
        }
        assert!(f.poll(&l).unwrap().to_string().len() + 16 < 4096);
        let mut next = Feed::enable(&l, false);
        assert!(next.poll(&l).is_none());
    }
}

#[cfg(all(test, not(windows)))]
mod reader_tests {
    use super::*;
    fn fixture() -> (Link, Feed) {
        let l = Link::preview();
        let mut f = Feed::enable(&l, true);
        f.index = json!({"people":{"072b3ff4":"Jason","d058819f":"Lucia","00000001":"Andy","00000002":"Cal"},
            "messages":{"00000001":["000000aa","00000019","00000001"],
                "00000002":["000000aa","00000002","072b3ff4"],
                "00000003":["000000bb","00000003","00000002"],
                "00000004":["000000cc","00000004","00000001"],
                "00000005":["000000aa","00000005","00000002"]},
            "threads":{"000000aa":["072b3ff4","00000001"],"000000bb":["072b3ff4","00000002"],
                       "000000cc":["d058819f","00000001"]}});
        f.labels.insert("00000019".into(), "Hi".into());
        f.labels.insert("00000002".into(), "Reply".into());
        l.set(193, f.session);
        l.set(200, 1);
        l.set(201, 0x072b3ff4);
        l.set(202, 5);
        l.set(203, 2);
        for i in 0..5 {
            l.set(START + i, i as u32 + 1)
        }
        l.set(START + CAP, 0xbb);
        l.set(START + CAP + 1, 0xaa);
        (l, f)
    }
    #[test]
    fn history_uses_real_thread_order_and_sender() {
        let (l, mut f) = fixture();
        let first = f.poll(&l).unwrap();
        assert_eq!(first["rows"].as_array().unwrap().len(), 4);
        assert_eq!(
            first["rows"][0],
            json!(["000000bb", "Cal", "Cal", false, "Message unavailable"])
        );
        assert_eq!(
            first["rows"][1],
            json!(["000000aa", "Andy", "Andy", false, "Hi"])
        );
        assert_eq!(first["rows"][2][3], true);
        assert_eq!(first["rows"][3][2], "Unknown contact");
        assert!(f.poll(&l).is_none());
        l.set(194, 1);
        l.set(195, 3);
        l.set(196, 1);
        l.set(197, 2);
        l.set(198, 4);
        let note = f.poll(&l).unwrap();
        assert_eq!(note["names"], json!(["Andy"]));
        assert_eq!(note["threads"], json!(["000000aa"]));
        assert!(f.poll(&l).is_none());
        l.set(200, 2);
        l.set(201, 0xd058819f);
        let switched = f.poll(&l).unwrap();
        assert_eq!(switched["rows"].as_array().unwrap().len(), 1);
        assert_eq!(switched["rows"][0][0], "000000cc");
        l.set(200, 0);
        l.set(201, 0);
        assert_eq!(f.poll(&l).unwrap()["whatUpBook"], 0);
        assert!(f.poll(&l).is_none());
    }
    #[test]
    fn cards_use_only_the_label_on_the_delivered_row() {
        let (l, mut f) = fixture();
        f.index["places"] = json!({"00000001":["00000010","jetty"],
            "00000002":["00000020","trailer"],"00000004":["00000010","trailer"]});
        f.labels.insert("00000010".into(), "Example pier".into());
        let first = f.poll(&l).unwrap();
        assert_eq!(
            first["rows"][1][5],
            json!({"place":"Example pier","symbol":"jetty"})
        );
        assert_eq!(first["rows"][2].as_array().unwrap().len(), 5);
        assert_eq!(first.to_string().matches("Example pier").count(), 1);
    }
    #[test]
    fn live_details_are_scoped_and_optional() {
        let (l, mut f) = fixture();
        l.set(204, 3);
        l.set(205, 1);
        l.set(206, 1);
        l.set(207, 1);
        l.set(208, 1);
        let b = START + CAP + 4096;
        for (off, row) in [
            (0, [0xaa, 77, 1]),
            (96 * 3, [5, 78, 2]),
            (224 * 3, [10, 77, 90]),
        ] {
            for (i, key) in row.into_iter().enumerate() {
                l.set(b + off + i, key);
            }
        }
        f.labels.insert("0000004d".into(), "Friend".into());
        f.labels.insert("0000004e".into(), "Correct name".into());
        f.labels.insert("0000005a".into(), "~1~ left".into());
        let p = f.poll(&l).unwrap();
        assert_eq!(
            p["reminders"][0],
            json!(["Friend", "Open in game for details"])
        );
        let p = f.poll(&l).unwrap();
        assert_eq!(p["rows"][3][1], "Friend");
        assert_eq!(p["rows"][3][2], "Correct name");
        assert_eq!(p["rows"][3][5], json!({"unread":true,"attachment":"post"}));
        l.set(200, 2);
        l.set(206, 129);
        assert!(f.poll(&l).is_none());
        l.set(206, 0);
        l.set(208, 0);
        l.set(205, 0);
        let p = f.poll(&l).unwrap();
        assert_eq!(p["rows"][3][2], "Unknown contact");
        assert!(p.get("reminders").is_none());
    }
    #[test]
    fn long_history_reassembles_and_can_be_replaced() {
        let (l, mut f) = fixture();
        f.labels.insert("00000019".into(), "\"".repeat(1500));
        l.set(202, 700);
        for i in 0..700 {
            l.set(START + i, 1);
        }
        let mut n = 0;
        let mut part = 0;
        while let Some(p) = f.poll(&l) {
            assert!(p.to_string().len() + 16 < 4096);
            assert_eq!(p["part"], part);
            n += p["rows"].as_array().unwrap().len();
            part += 1;
            assert_eq!(p["done"], n == 700);
        }
        assert_eq!(n, 700);
        f.pause();
        assert_eq!(f.poll(&l).unwrap()["part"], 0);
        l.set(200, 4);
        l.set(202, 0);
        let empty = f.poll(&l).unwrap();
        assert_eq!(empty["part"], 0);
        assert_eq!(empty["done"], true);
        assert!(f.poll(&l).is_none());
    }
}
