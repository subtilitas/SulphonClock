#pragma once
/* ═══════════════════════════════════════════════════════════════════════════
   s_http.h — MiniServer: a small non-blocking HTTP/1.1 server (GET only), API-compatible with the
   handful of WebServer calls the control panel uses.

   Why: the stock WebServer::handleClient() waits up to 5 s for EACH accepted connection to send
   its request. Browsers open several speculative, idle connections to a host, so one Chrome tab
   (or a phone) froze the panel for 20-30 s and real requests starved. Here connections sit in a
   pool of 4 and are only served once a full request header has arrived; idle ones just time out.
   ═══════════════════════════════════════════════════════════════════════════ */
#include <WiFi.h>
#include <functional>
#ifndef CONTENT_LENGTH_UNKNOWN
  #define CONTENT_LENGTH_UNKNOWN ((size_t)-1)
#endif

class MiniServer {
 public:
  typedef std::function<void()> Handler;
  explicit MiniServer(uint16_t port) : _srv(port) {}
  void on(const char* uri, Handler h) { if (_nh < 12) { _uri[_nh] = uri; _h[_nh] = h; _nh++; } }
  void begin() { _srv.begin(); _up = true; }
  void stop() {
    for (auto& s : _slot) if (s.used) { s.c.stop(); s.used = false; }
    if (_up) { _srv.stop(); _up = false; }
  }
  bool hasArg(const String& k) { return _find(k) >= 0; }
  String arg(const String& k) { int i = _find(k); return i >= 0 ? _v[i] : String(""); }
  // Value of a request header ("" if absent). The name is matched without regard to case.
  String header(const char* name) {
    if (!_req) return String("");
    String low = *_req; low.toLowerCase();
    String key = String("\n") + name + ":"; key.toLowerCase();
    int i = low.indexOf(key); if (i < 0) return String("");
    int a = i + key.length(), e = _req->indexOf('\n', a); if (e < 0) e = _req->length();
    String v = _req->substring(a, e); v.trim(); return v;
  }
  void setContentLength(size_t n) { _unknown = (n == CONTENT_LENGTH_UNKNOWN); }
  void sendHeader(const String& n, const String& v) { _hdr += n; _hdr += ": "; _hdr += v; _hdr += "\r\n"; }
  void send(int code, const char* type = "text/plain", const String& body = String("")) {
    String h = String("HTTP/1.1 ") + code + (code == 200 ? " OK" : code == 303 ? " See Other" : code == 400 ? " Bad Request" : code == 403 ? " Forbidden" : code == 404 ? " Not Found" : code == 405 ? " Method Not Allowed" : " ") + "\r\n";
    h += "Content-Type: "; h += type; h += "\r\nConnection: close\r\nCache-Control: no-store\r\n"; h += _hdr;
    if (!_unknown) { h += "Content-Length: "; h += (unsigned)body.length(); h += "\r\n"; }
    h += "\r\n";
    _raw(h.c_str(), h.length());
    if (body.length()) _raw(body.c_str(), body.length());
    _sent = true;
  }
  void sendContent(const String& s) { _write(s.c_str(), s.length()); }
  void sendContent(const char* s) { _write(s, strlen(s)); }
  void sendBytes(const uint8_t* p, size_t n) {                 // binary body (may contain zeros)
    if (_out.length()) { _raw(_out.c_str(), _out.length()); _out = ""; }
    _raw((const char*)p, n);
  }

  void handleClient() {
    WiFiClient nc = _srv.available();                         // non-blocking accept
    if (nc) {
      int fi = -1; uint32_t oldest = 0xFFFFFFFF;
      for (int i = 0; i < 4; i++) { if (!_slot[i].used) { fi = i; break; } if (_slot[i].t < oldest) { oldest = _slot[i].t; fi = i; } }
      if (_slot[fi].used) _slot[fi].c.stop();                 // pool full: drop the oldest (idle) connection
      _slot[fi].c = nc; _slot[fi].c.setNoDelay(true); _slot[fi].t = millis(); _slot[fi].buf = ""; _slot[fi].used = true;
    }
    for (int i = 0; i < 4; i++) {
      Slot& s = _slot[i]; if (!s.used) continue;
      while (s.c.available() && s.buf.length() < 3000) s.buf += (char)s.c.read();
      if (s.buf.indexOf("\r\n\r\n") >= 0 || s.buf.indexOf("\n\n") >= 0) { _dispatch(s); s.c.flush(); s.c.stop(); s.used = false; }
      else if (millis() - s.t > 6000 || s.buf.length() >= 3000 || (!s.c.connected() && !s.c.available())) { s.c.stop(); s.used = false; }
    }
  }

 private:
  struct Slot { WiFiClient c; String buf; uint32_t t = 0; bool used = false; };
  WiFiServer _srv; bool _up = false;
  const char* _uri[12]; Handler _h[12]; int _nh = 0;
  Slot _slot[4];
  WiFiClient* _cur = nullptr; String _out, _hdr; bool _unknown = false, _sent = false;
  enum { MAXQ = 64 };                                        // the alarm form sends 47 pairs
  String _k[MAXQ], _v[MAXQ]; int _nq = 0; const String* _req = nullptr;

  int _find(const String& k) { for (int i = 0; i < _nq; i++) if (_k[i] == k) return i; return -1; }
  static String _dec(const String& s) {
    String o; o.reserve(s.length());
    for (unsigned i = 0; i < s.length(); i++) {
      char c = s[i];
      if (c == '+') o += ' ';
      else if (c == '%' && i + 2 < s.length() + 0 && isxdigit(s[i + 1]) && isxdigit(s[i + 2])) { o += (char)strtol(s.substring(i + 1, i + 3).c_str(), nullptr, 16); i += 2; }
      else o += c;
    }
    return o;
  }
  void _raw(const char* p, size_t n) { if (_cur) _cur->write((const uint8_t*)p, n); }
  void _write(const char* p, size_t n) {                      // buffered body writes: few big TCP segments, not hundreds of tiny ones
    _out.concat(p, n);
    if (_out.length() >= 1400) { _raw(_out.c_str(), _out.length()); _out = ""; }
  }
  void _dispatch(Slot& s) {
    _cur = &s.c; _out = ""; _hdr = ""; _unknown = false; _sent = false; _nq = 0; _req = &s.buf;
    bool tooMany = false;
    int e = s.buf.indexOf('\n'); String line = s.buf.substring(0, e < 0 ? s.buf.length() : e); line.trim();
    int sp1 = line.indexOf(' '), sp2 = line.lastIndexOf(' ');
    String target = (sp1 > 0 && sp2 > sp1) ? line.substring(sp1 + 1, sp2) : String("/");
    String method = sp1 > 0 ? line.substring(0, sp1) : String("");
    int q = target.indexOf('?'); String path = q < 0 ? target : target.substring(0, q);
    if (q >= 0) {                                             // query string -> key/value pairs
      String qs = target.substring(q + 1); int pos = 0;
      while (pos < (int)qs.length()) {
        int amp = qs.indexOf('&', pos); if (amp < 0) amp = qs.length();
        String pair = qs.substring(pos, amp);
        if (pair.length() && _nq >= MAXQ) { tooMany = true; break; }
        if (pair.length()) { int eq = pair.indexOf('='); _k[_nq] = _dec(eq < 0 ? pair : pair.substring(0, eq)); _v[_nq] = eq < 0 ? String("") : _dec(pair.substring(eq + 1)); _nq++; }
        pos = amp + 1;
      }
    }
    bool found = false;
    if (method != "GET") { send(405, "text/plain", "GET only"); found = true; }       // also refuses CORS preflight (OPTIONS)
    else if (tooMany) { send(400, "text/plain", "too many parameters"); found = true; }
    else for (int i = 0; i < _nh; i++) if (path == _uri[i]) { _h[i](); found = true; break; }
    if (!found) send(404, "text/plain", "not found");
    if (!_sent) send(200, "text/plain", "");                  // a handler that sent nothing
    if (_out.length()) { _raw(_out.c_str(), _out.length()); _out = ""; }
    _cur = nullptr; _req = nullptr;
  }
};
