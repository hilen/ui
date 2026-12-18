use url::Url;

fn host_of(address: &str) -> Option<String> {
    let url = Url::parse(address.trim()).ok()?;
    if !matches!(url.scheme(), "http" | "https") {
        return None;
    }
    url.host_str().map(str::to_owned)
}

pub(super) fn outside_host(url: &str, shown: &str, own: &str) -> Option<String> {
    let host = host_of(url)?;
    if host == own {
        return None;
    }
    let shown = shown.trim();
    let named = host_of(shown).or_else(|| host_of(&format!("https://{shown}")));
    (named.as_deref() != Some(host.as_str())).then_some(host)
}
