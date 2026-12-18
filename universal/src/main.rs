#![cfg_attr(windows, windows_subsystem = "windows")]
mod lens;
mod link;
mod updates;
use updates::Updates;
mod menu;
mod pair;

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
use std::sync::Mutex;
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

struct Session {
    link: Link,

    manual: AtomicBool,
    credentials: Mutex<pair::Pairing>,
    updates: Arc<Mutex<Updates>>,
    host: String,
    pairing: Semaphore,
    client: Semaphore,
}
type App = Arc<Session>;
const WEB: &str = include_str!("../web/index.html");
const JS: &str = include_str!("../web/phone.js");
const CSS: &str = include_str!("../web/phone.css");
const ART: &str = include_str!("../web/dusk.svg");

fn asset(mime: &'static str, content: impl IntoResponse) -> Response {
    ([("content-type",mime),("cache-control","no-store"),("referrer-policy","no-referrer"),
      ("x-content-type-options","nosniff"), ("content-security-policy",
      "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self'; manifest-src 'self'; connect-src 'self'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'")],content).into_response()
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
async fn socket(ws: WebSocketUpgrade, headers: HeaderMap, State(app): State<App>) -> Response {
    if headers.get("host").and_then(|v| v.to_str().ok()) != Some(&app.host)
        || headers.get("origin").and_then(|v| v.to_str().ok())
            != Some(&format!("http://{}", app.host))
    {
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
async fn connected(mut sock: WebSocket, app: App) {
    let Ok(p) = app.pairing.try_acquire() else {
        return;
    };
    let Some(auth) = hello(&mut sock).await else {
        return;
    };
    drop(p);
    let Ok(_one) = app.client.try_acquire() else {
        let _ = send(&mut sock, serde_json::json!({"busy":true}).to_string()).await;
        return;
    };
    if app.link.ended() {
        return;
    }
    let result = app.credentials.lock().unwrap().authorize(&auth);
    match result {
        Err(reason) => {
            let _ = send(
                &mut sock,
                serde_json::json!({"pair":false,"reason":reason}).to_string(),
            )
            .await;
            return;
        }
        Ok(Some((key, saved))) => {
            app.manual.store(false, Ordering::Release);
            app.link.set(19, 5);
            if !send(
                &mut sock,
                serde_json::json!({"key":key,"saved":saved}).to_string(),
            )
            .await
            {
                return;
            }
        }
        Ok(None) => (),
    }
    let link = &app.link;

    link.set(19, 2);
    let mut timer = interval(Duration::from_millis(100));
    timer.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Skip);
    let mut last_input = Instant::now() - Duration::from_secs(1);
    let mut heartbeat = Instant::now();
    let mut watcher = None;
    let mut ready = false;
    let mut seen = 0;
    let mut next = Instant::now();
    let prompts = std::env::args().nth(5);
    loop {
        tokio::select! {
            _=timer.tick()=>{
                if Instant::now()>=next{
                    Updates::check(&app.updates,"auto");
                    next=Instant::now()+Duration::from_secs(300);
                }
                let info=app.updates.lock().unwrap().info(&mut seen);
                if let Some(info)=info && !send(&mut sock,info.to_string()).await{break}
                if heartbeat.elapsed()>Duration::from_secs(12){break}
                if let Some(mut data)=link.snapshot() {
                    if link.get(211)==1 && data["live"]==true {
                        data["lens"]=serde_json::json!(link.get(222));
                    }
                    if data["phone"]!=true {ready=false}
                    if menu::Menu::poll(&mut watcher,data["phone"]==true){ready=true}
                    if ready{
                        data["gridReady"]=serde_json::Value::Bool(true);
                    }
                    if !send(&mut sock,data.to_string()).await {break}
                }
            }
            msg=sock.recv()=>{
                let msg=match msg{
                    Some(Ok(Message::Text(msg)))=>msg.to_string(),
                    Some(Ok(Message::Ping(_)|Message::Pong(_)))=>continue,
                    _=>break
                };
                if let Some(cmd)=msg.strip_prefix("updates:"){
                    if matches!(cmd,"dev"|"release"|"off"|"check"){ Updates::check(&app.updates,cmd); }
                    continue;
                }
                if let Some(pose)=msg.strip_prefix("cam:"){
                    if !lens::input(link,pose){break}
                    continue;
                }
                if msg=="ping" {heartbeat=Instant::now();continue}
                let Some(id)=action(&msg) else{break};
                let mut accepted=None;
                if last_input.elapsed()>=Duration::from_millis(160) {
                    ready=false;
                    if id==1 {watcher=prompts.as_deref().and_then(menu::Menu::watch)}
                    accepted=link.post(id);
                    if accepted.is_none() || id!=1 {watcher=None}
                    last_input=Instant::now();
                }
                if !send(&mut sock,serde_json::json!({"request":accepted}).to_string()).await {break}
            }
        }
    }

    if link.get(211) == 1 {
        link.set(214, 0);
        link.set(212, 0);
    }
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
        page.push_str(&format!("</svg><h2>Code {}</h2></body>", link.get(180)));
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
async fn lifetime(app: App) {
    let mut page = if app.manual.load(Ordering::Acquire) {
        PairPage::new(&app.link)
    } else {
        PairPage(None)
    };
    let mut idle = Instant::now();
    loop {
        if app.link.ended() {
            return;
        }
        let status = app.link.get(19);
        if status != 1 {
            page.clear()
        }
        match status {
            2 => {
                page.clear();
                idle = Instant::now()
            }
            _ if app.manual.load(Ordering::Acquire)
                && idle.elapsed() > Duration::from_secs(120) =>
            {
                app.link.set(19, 4);
                return;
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
    #[cfg(windows)]
    let path = std::env::current_exe()
        .ok()
        .map(|p| p.with_file_name("Universal.key"));
    #[cfg(not(windows))]
    let path = std::env::var_os("VP_PREVIEW_DIR")
        .map(|p| std::path::PathBuf::from(p).join("Universal.key"));
    let updates = Arc::new(Mutex::new(Updates::new(
        path.as_ref().and_then(|p| p.parent().map(|d| d.to_owned())),
    )));
    let Some(credentials) = pair::Pairing::new(path) else {
        return fail();
    };
    let manual = credentials.open;
    let url = format!("http://{addr}/");
    #[cfg(not(windows))]
    println!("{url} {}", if manual { credentials.pin } else { 0 });
    if manual {
        link.set(180, credentials.pin);
        if !qr(&link, &url) {
            return fail();
        }
    }
    let app = Arc::new(Session {
        link,
        updates,
        credentials: Mutex::new(credentials),
        manual: AtomicBool::new(manual),
        host: addr.to_string(),
        pairing: Semaphore::new(8),
        client: Semaphore::new(1),
    });
    let r = Router::new()
        .route(
            "/",
            get(|State(app): State<App>| async move {
                let content = app.updates.lock().unwrap().asset("html", WEB);
                asset("text/html; charset=utf-8", content)
            }),
        )
        .route(
            "/phone.css",
            get(|State(app): State<App>| async move {
                let content = app.updates.lock().unwrap().asset("css", CSS);
                asset("text/css", content)
            }),
        )
        .route(
            "/phone.js",
            get(|State(app): State<App>| async move {
                let content = app.updates.lock().unwrap().asset("js", JS);
                asset("text/javascript", content)
            }),
        )
        .route("/dusk.svg", get(|| async { asset("image/svg+xml", ART) }))
        .route(
            "/app.webmanifest",
            get(|| async {
                asset(
                    "application/manifest+json",
                    include_str!("../web/app.webmanifest"),
                )
            }),
        )
        .route(
            "/icon.svg",
            get(|| async { asset("image/svg+xml", include_str!("../web/icon.svg")) }),
        )
        .route(
            "/icon.png",
            get(|| async {
                (
                    [("content-type", "image/png")],
                    include_bytes!("../web/icon.png").as_slice(),
                )
            }),
        )
        .route("/link", get(socket))
        .with_state(app.clone());
    app.link.set(19, if manual { 1 } else { 5 });
    tokio::select! {
        _=axum::serve(tcp,r)=>app.link.set(19,3),
        _=lifetime(app.clone())=>()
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
