#![cfg_attr(windows, windows_subsystem = "windows")]
mod link;
mod lens;
mod whatup;
mod menu;
mod trust;
use axum::{
    Router,
    extract::{
        State,
        ws::{Message, WebSocket, WebSocketUpgrade},
    },
    http::{HeaderMap, StatusCode},
    response::{IntoResponse, Response},
    routing::get,
};
use link::Link;
use qrcode::{Color, QrCode};
use std::sync::atomic::{AtomicBool, Ordering};
use std::{
    net::{Ipv4Addr, SocketAddrV4, UdpSocket},
    sync::Arc,
    time::Duration,
};
use tokio::{
    net::TcpListener,
    sync::Semaphore,
    time::{Instant, interval, timeout},
};
use trust::{Channel, Trust};

struct Session {
    link: Link,
    token: String,
    manual: AtomicBool,
    trust: Trust,
    host: String,
    pairing: Semaphore,
    client: Semaphore,
}
type App = Arc<Session>;
const WEB: &str = include_str!("../web/index.html");
const JS: &str = include_str!("../web/phone.js");
const CSS: &str = include_str!("../web/phone.css");
const ART: &str = include_str!("../web/dusk.svg");

fn asset(mime: &'static str, content: &'static str) -> Response {
    ([("content-type",mime),("cache-control","no-store"),("referrer-policy","no-referrer"),
      ("x-content-type-options","nosniff"), ("content-security-policy",
      "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self'; connect-src 'self'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'")],content).into_response()
}
fn action(s: &str) -> Option<u32> {
    [
        "open",
        "up",
        "down",
        "left",
        "right",
        "select",
        "back",
        "accept",
        "decline",
        "respond",
        "photo",
        "reminders",
        "answer",
        "tabLeft",
        "tabRight",
        "extra",
        "options",
        "gridSelect",
    ]
    .iter()
    .position(|&a| a == s)
    .map(|i| i as u32 + 1)
}
// Only record connection milestones. Never write addresses, challenges or game data.
fn connection_state(message: &str) {
    #[cfg(windows)]
    if let Ok(exe) = std::env::current_exe() {
        let _ = std::fs::write(exe.with_file_name("Connection.status"), message);
    }
    #[cfg(not(windows))]
    let _ = message;
}
async fn socket(ws: WebSocketUpgrade, headers: HeaderMap, State(app): State<App>) -> Response {
    if headers.get("host").and_then(|v| v.to_str().ok()) != Some(&app.host)
        || headers.get("origin").and_then(|v| v.to_str().ok())
            != Some(&format!("http://{}", app.host))
    {
        connection_state("Request reached PC but the host or origin was wrong");
        return StatusCode::FORBIDDEN.into_response();
    }
    ws.max_message_size(128)
        .max_frame_size(128)
        .on_upgrade(move |sock| connected(sock, app))
}
async fn send(sock: &mut WebSocket, msg: String) -> bool {
    matches!(
        timeout(Duration::from_secs(2), sock.send(Message::Text(msg.into()))).await,
        Ok(Ok(()))
    )
}
async fn hello(sock: &mut WebSocket) -> Option<String> {
    match timeout(Duration::from_secs(5), sock.recv())
        .await
        .ok()??
        .ok()?
    {
        Message::Text(s) => Some(s.to_string()),
        _ => None,
    }
}
async fn deliver(sock: &mut WebSocket, secure: &mut Option<Channel>, data: String) -> bool {
    let Some(c) = secure else {
        return send(sock, data).await;
    };
    let Some(bytes) = c.tx.seal(&data) else {
        return false;
    };
    matches!(
        timeout(
            Duration::from_secs(2),
            sock.send(Message::Binary(bytes.into()))
        )
        .await,
        Ok(Ok(()))
    )
}
async fn connected(mut sock: WebSocket, app: App) {
    let Ok(p) = app.pairing.try_acquire() else {
        return;
    };
    connection_state("WebSocket reached the PC");
    let Some(auth) = hello(&mut sock).await else {
        return;
    };
    let qr = app
        .manual
        .load(Ordering::Acquire)
        .then_some(app.token.as_str());
    let (mut secure, enroll) = if qr == Some(auth.as_str()) {
        (None, None)
    } else {
        let Some(h) = app.trust.start(&auth, qr) else {
            connection_state("No matching pairing or expired QR");
            let _ = send(&mut sock, serde_json::json!({"pair":false}).to_string()).await;
            return;
        };
        connection_state(if auth.starts_with("resume:") { "Saved phone reached PC, waiting for confirmation" } else { "New phone reached PC, waiting for confirmation" });
        if !send(&mut sock, h.hello.clone()).await {
            return;
        }
        let Some(answer) = hello(&mut sock).await else {
            return;
        };
        let Some((c, key)) = h.finish(&answer) else {
            connection_state("Phone did not confirm the same key");
            return;
        };
        (Some(c), key)
    };
    drop(p);
    let Ok(_one) = app.client.try_acquire() else {
        let _ = send(&mut sock, serde_json::json!({"busy":true}).to_string()).await;
        return;
    };
    if let Some(key) = enroll {
        if !app.manual.load(Ordering::Acquire) || app.trust.save(key).is_err() {
            let _ = deliver(
                &mut sock,
                &mut secure,
                serde_json::json!({"saved":false}).to_string(),
            )
            .await;
            return;
        }
    }
    if secure.is_some() {
        app.manual.store(false, Ordering::Release);
        app.link.set(19, 5);
        if !deliver(
            &mut sock,
            &mut secure,
            serde_json::json!({"saved":true}).to_string(),
        )
        .await
        {
            return;
        }
    }
    let link = &app.link;
    link.set(192, 0);
    let mut camera=lens::Lens::new();
    let mut feed: Option<whatup::Feed> = None;
    let mut reader = false;
    connection_state("Connected");
    link.set(19, 2);
    let mut timer = interval(Duration::from_millis(100));
    timer.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Skip);
    let mut last_input = Instant::now() - Duration::from_secs(1);
    let mut heartbeat = Instant::now();
    let mut watcher = None;
    let mut ready = false;
    let prompts = std::env::args().nth(5);
    loop {
        tokio::select! {
            _=timer.tick()=>{
                if heartbeat.elapsed()>Duration::from_secs(12){break}
                if let Some(mut data)=if reader { link.snapshot_for(true) } else { link.snapshot() } {
                    if secure.is_some() && data["live"]==true {
                        if link.get(211)==1 {
                            data["lens"]=serde_json::json!(link.get(222));
                            data["canView"]=serde_json::json!(camera.available());
                            if let Some(frame)=camera.poll() {
                                let Some(bytes)=secure.as_mut().and_then(|c|c.tx.seal_bytes(&frame)) else{break};
                                if !matches!(timeout(Duration::from_secs(2),sock.send(Message::Binary(bytes.into()))).await,Ok(Ok(()))){break}
                            }
                            if let Some(status)=camera.status(){data["viewState"]=serde_json::json!(status);}
                        }
                        if let Some(active)=feed.as_mut() {
                            if let Some(packet)=active.poll(link) {
                                if !deliver(&mut sock,&mut secure,packet.to_string()).await {break}
                            }
                        } else {
                            data["whatUpTest"]=serde_json::Value::Bool(true);
                            data["whatUpReader"]=serde_json::Value::Bool(link.reader_capable());
                        }
                    }
                    if data["live"]!=true {
                        if let Some(active)=feed.as_mut(){active.pause();}
                    }
                    if data["phone"]!=true {ready=false}
                    if menu::Menu::poll(&mut watcher,data["phone"]==true){ready=true}
                    if ready{
                        data["gridReady"]=serde_json::Value::Bool(true);
                    }
                    if !deliver(&mut sock,&mut secure,data.to_string()).await {break}
                }
            }
            msg=sock.recv()=>{
                let msg=match (msg,&mut secure){
                    (Some(Ok(Message::Text(msg))),None)=>msg.to_string(),
                    (Some(Ok(Message::Binary(bytes))),Some(c))=>match c.rx.open(&bytes){Some(v)=>v,None=>break},
                    (Some(Ok(Message::Ping(_)|Message::Pong(_))),_)=>continue,
                    _=>break
                };
                if let Some(pose)=msg.strip_prefix("cam:"){
                    if secure.is_none()||!camera.input(link,pose){break}
                    continue;
                }
                if matches!(msg.as_str(),"whatup-v1"|"whatup-v2") && secure.is_some() {
                    if feed.is_none(){
                        reader=msg=="whatup-v2" && link.reader_capable();
                        feed=Some(whatup::Feed::enable(link,reader));
                    }
                    continue;
                }
                if msg=="ping" {heartbeat=Instant::now();continue}
                let (id, thread) = if let Some((cmd,key))=msg.split_once(':') {
                    if !reader || secure.is_none() || key.len()!=8 || !key.bytes().all(|c| c.is_ascii_hexdigit()) { break }
                    let Ok(thread)=u32::from_str_radix(key,16) else { break };
                    let Some(id)=action(cmd) else { break };
                    if thread==0 || !matches!(id,2|3|6|7) { break }
                    (id,thread)
                } else {
                    let Some(id)=action(&msg) else{break};
                    (id,0)
                };
                let mut accepted=None;
                if last_input.elapsed()>=Duration::from_millis(160) {
                    ready=false;
                    if id==1 {watcher=prompts.as_deref().and_then(menu::Menu::watch)}
                    accepted=if thread==0 {link.post(id)} else {link.post_checked(id,thread)};
                    if accepted.is_none() || id!=1 {watcher=None}
                    last_input=Instant::now();
                }
                if !deliver(&mut sock,&mut secure,serde_json::json!({"request":accepted}).to_string()).await {break}
            }
        }
    }
    link.set(192, 0);
    if link.get(211)==1{link.set(214,0);link.set(212,0);}
    connection_state("Disconnected, waiting for phone");
    link.set(19, 5);
}

fn lan(bind: &str) -> Option<Ipv4Addr> {
    let ip = if bind == "auto" {
        // Choose the route without sending any traffic.
        let sock = UdpSocket::bind("0.0.0.0:0").ok()?;
        sock.connect("192.0.2.1:80").ok()?;
        sock.local_addr()
            .ok()?
            .ip()
            .to_string()
            .parse::<Ipv4Addr>()
            .ok()?
    } else {
        bind.parse().ok()?
    };
    (ip.is_private() || ip.is_loopback()).then_some(ip)
}
fn qr(link: &Link, url: &str) -> bool {
    let Ok(grid) = QrCode::new(url) else {
        return false;
    };
    let n = grid.width();
    if n > 57 {
        return false;
    }
    for (i, chunk) in grid.to_colors().chunks(32).enumerate() {
        let bits = chunk
            .iter()
            .enumerate()
            .fold(0, |v, (j, &col)| v | (u32::from(col == Color::Dark) << j));
        link.set(64 + i, bits)
    }
    link.set(20, n as u32);
    true
}
// Optional pairing fallback if the compositor hides the ViceHook overlay.
// Create exclusively, and keep it only for the initial two-minute pairing window.
struct PairPage(Option<std::path::PathBuf>);
impl PairPage {
    fn new(link: &Link) -> Self {
        if link.get(21) == 0 {
            return Self(None);
        }
        let Ok(exe) = std::env::current_exe() else {
            return Self(None);
        };
        let path = exe.with_file_name("Pair.html");
        let n = link.get(20);
        let mut page = format!(
            r#"<!doctype html><meta charset="utf-8"><title>Vice Phone</title><body style="text-align:center;background:#211935;color:#fff;font:20px system-ui"><h1>Vice Phone</h1><p>Scan on the same Wi-Fi. Keep this code private.</p><svg viewBox="-4 -4 {0} {0}" width="420" style="background:white" shape-rendering="crispEdges">"#,
            n + 8
        );
        for i in 0..n * n {
            if link.get(64 + (i / 32) as usize) & (1 << (i % 32)) != 0 {
                page.push_str(&format!(
                    r#"<rect x="{}" y="{}" width="1" height="1"/>"#,
                    i % n,
                    i / n
                ));
            }
        }
        page.push_str("</svg></body>");
        use std::io::Write;
        if let Ok(mut f) = std::fs::File::create_new(&path) {
            let _ = f.write_all(page.as_bytes());
            return Self(Some(path));
        }
        Self(None)
    }
    fn clear(&mut self) {
        if let Some(path) = self.0.take() {
            let _ = std::fs::remove_file(path);
        }
    }
}
impl Drop for PairPage {
    fn drop(&mut self) {
        self.clear()
    }
}
fn advertising(status: u32, known: bool) -> bool {
    known && matches!(status, 1 | 5)
}
// A QR timeout revokes the temporary token. It must not disable an existing
// Android pairing just because the user toggled the overlay.
fn expire_pairing(app: &Session) -> bool {
    app.manual.store(false, Ordering::Release);
    let known = app.trust.known();
    app.link.set(19, if known { 5 } else { 4 });
    known
}
async fn lifetime(app: App, addr: SocketAddrV4) {
    let mut page = if app.manual.load(Ordering::Acquire) {
        PairPage::new(&app.link)
    } else {
        PairPage(None)
    };
    // Advertise only to the local broadcast domain. No inbound UDP listener on the PC.
    let beacon = if addr.ip().is_private() {
        UdpSocket::bind((*addr.ip(), 0))
            .ok()
            .filter(|s| s.set_broadcast(true).is_ok() && s.set_nonblocking(true).is_ok())
    } else {
        None
    };
    let mut next = Instant::now();
    let mut idle = Instant::now();
    loop {
        if app.link.ended() {
            return;
        }
        let status = app.link.get(19);
        if status != 1 {
            page.clear()
        }
        if Instant::now() >= next && advertising(status, app.trust.known()) {
            if let Some(s) = &beacon
                && let Some(signed) = app.trust.beacon(&app.host)
            {
                let _ = s.send_to(
                    format!("{signed} {}", addr.port()).as_bytes(),
                    (Ipv4Addr::BROADCAST, 17890),
                );
            }
            next = Instant::now() + Duration::from_secs(3);
        }
        match status {
            2 => {
                page.clear();
                idle = Instant::now()
            }
            _ if app.manual.load(Ordering::Acquire)
                && idle.elapsed() > Duration::from_secs(120) =>
            {
                page.clear();
                if !expire_pairing(&app) {
                    return;
                }
            }
            _ => (),
        }
        tokio::time::sleep(Duration::from_millis(200)).await;
    }
}
async fn serve(link: Link, bind: &str, port: u16) {
    let fail = || link.set(19, 3);
    let Some(ip) = lan(bind) else { return fail() };
    if port < 1024 {
        return fail();
    }
    let addr = SocketAddrV4::new(ip, port);
    let Ok(tcp) = TcpListener::bind(addr).await else {
        return fail();
    };
    let manual = link.get(22) == 0;
    let path = if cfg!(windows) {
        std::env::current_exe()
            .ok()
            .map(|p| p.with_file_name("Paired.key"))
    } else {
        None
    };
    let trust = Trust::load(path);
    if !manual && !trust.known() {
        link.set(19, 6);
        return;
    }
    let Some(token) = trust::random() else {
        return fail();
    };
    if manual {
        let url = format!("http://{addr}/#{token}");
        if !qr(&link, &url) {
            return fail();
        }
        #[cfg(not(windows))]
        println!("{url}");
    }
    let app = Arc::new(Session {
        link,
        token,
        trust,
        manual: AtomicBool::new(manual),
        host: addr.to_string(),
        pairing: Semaphore::new(8),
        client: Semaphore::new(1),
    });
    let r = Router::new()
        .route(
            "/",
            get(|| async { asset("text/html; charset=utf-8", WEB) }),
        )
        .route("/phone.css", get(|| async { asset("text/css", CSS) }))
        .route("/phone.js", get(|| async { asset("text/javascript", JS) }))
        .route("/dusk.svg", get(|| async { asset("image/svg+xml", ART) }))
        .route("/link", get(socket))
        .with_state(app.clone());
    connection_state(if manual { "Listening for QR or saved phone" } else { "Listening for saved phone" });
    app.link.set(19, if manual { 1 } else { 5 });
    tokio::select! {
        _=axum::serve(tcp,r)=>app.link.set(19,3),
        _=lifetime(app.clone(), addr)=>()
    }
}
#[tokio::main(flavor = "current_thread")]
async fn main() {
    let args: Vec<String> = std::env::args().collect();
    #[cfg(windows)]
    {
        if !(5..=6).contains(&args.len()) {
            return;
        }
        let Ok(pid) = args[2].parse() else { return };
        if let Some(link) = Link::open(&args[1], pid) {
            serve(link, &args[3], args[4].parse().unwrap_or(0)).await;
        }
    }
    #[cfg(not(windows))]
    if args.get(1).is_some_and(|s| s == "--preview") {
        serve(Link::preview(), "127.0.0.1", 17891).await;
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn only_private_bind() {
        for value in ["::", "8.8.8.8", "0.0.0.0", "192.0.2.1", "bad"] {
            assert!(lan(value).is_none())
        }
        assert!(lan("192.168.10.1").is_some());
    }
    #[test]
    fn allowlist() {
        assert_eq!(action("select"), Some(6));
        assert_eq!(action("photo"), Some(11));
        assert_eq!(action("respond"), Some(10));
        assert_eq!(action("reminders"), Some(12));
        assert_eq!(action("answer"), Some(13));
        assert_eq!(action("tabLeft"), Some(14));
        assert_eq!(action("tabRight"), Some(15));
        assert_eq!(action("extra"), Some(16));
        assert_eq!(action("options"), Some(17));
        assert_eq!(action("gridSelect"), Some(18));
        assert_eq!(action("R"), None);
        for v in ["", "click", "OPEN", "Alt", "open\n", "1", "next"] {
            assert_eq!(action(v), None)
        }
    }
    #[test]
    fn one_command_per_ack() {
        let link = Link::preview();
        assert_eq!(link.post(1), None);
        link.set(5, 13);
        assert_eq!(link.post(4), Some(1));
        assert_eq!(link.get(16), 4);
        assert_eq!(link.post(2), None);
        link.set(12, 1);
        assert_eq!(link.post(7), Some(2));
        link.set(2, 1);
        assert!(link.snapshot().is_none());
    }
    #[test]
    fn qr_capacity() {
        let link = Link::preview();
        assert!(qr(
            &link,
            "http://192.168.255.255:65535/#abcdef1234567890abcdef1234567890"
        ));
        assert!((21..=57).contains(&link.get(20)));
    }
}

#[cfg(all(test, not(windows)))]
#[test]
fn qr_expiration_keeps_only_saved_phones() {
    let path=std::env::temp_dir().join(trust::random().unwrap());
    for known in [false,true] {
        let trust=Trust::load(Some(path.clone()));
        if known {trust.save([7;32]).unwrap()}
        let s=Session{link:Link::preview(),token:"test".into(),trust,
            manual:AtomicBool::new(true),host:"127.0.0.1:17890".into(),
            pairing:Semaphore::new(1),client:Semaphore::new(1)};
        assert_eq!(advertising(1,known),known);
        assert!(!advertising(2,known));
        assert_eq!(expire_pairing(&s),known);
        assert!(!s.manual.load(Ordering::Acquire));
        assert_eq!(s.link.get(19),if known {5}else{4});
        assert_eq!(advertising(s.link.get(19),known),known);
    }
    std::fs::remove_file(path).unwrap();
}
