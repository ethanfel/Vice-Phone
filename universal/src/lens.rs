use crate::Link;

// The browser sends only two touch axes and zoom. No capture, OS sensors or file access.
pub fn input(l: &Link, msg: &str) -> bool {
    let mut axes = [0i32; 3];
    let mut it = msg.split(',');
    for v in &mut axes {
        let Some(n) = it
            .next()
            .and_then(|s| s.parse::<i32>().ok())
            .filter(|n| (-1000..=1000).contains(n))
        else {
            return false;
        };
        *v = n;
    }
    if it.next().is_some() {
        return false;
    }
    if l.get(211) != 1 {
        return true;
    }
    let active = axes != [0; 3] && l.get(5) & 29 == 29 && l.get(209) == 0;
    let seq = l.get(212).wrapping_add(2) & !1;
    l.set(212, seq | 1);
    l.set(214, active as u32);
    for (i, n) in axes.iter().enumerate() {
        l.set(215 + i, *n as u32)
    }
    l.set(213, l.now());
    l.set(212, seq);
    true
}
#[cfg(all(test, not(windows)))]
#[test]
fn camera_gate() {
    let l = Link::preview();
    l.set(211, 1);
    assert!(!input(&l, "3,0,0,0"));
    assert!(!input(&l, "-1001,0,0"));
    assert!(input(&l, "100,-50,0"));
    assert_eq!(l.get(214), 0);
    l.set(5, 29);
    assert!(input(&l, "100,-50,0"));
    assert_eq!(l.get(214), 1);
    assert_eq!(l.get(216) as i32, -50);
    input(&l, "0,0,0");
    assert_eq!(l.get(214), 0);
}
