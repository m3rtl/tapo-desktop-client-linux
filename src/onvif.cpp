// Tapo Desktop Client – minimal ONVIF client (SOAP over HTTP, WS-Security digest)
#include "onvif.h"
#include "i18n.h"

extern "C" {
#include <libavutil/base64.h>
#include <libavutil/mem.h>
#include <libavutil/sha.h>
}

#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <random>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

// ------------------------------------------------------------------ helpers

static void random_bytes(unsigned char* b, size_t n) {
    std::random_device rd;
    for (size_t i = 0; i < n; i++) b[i] = (unsigned char)rd();
}

static std::string uuid4() {
    unsigned char b[16];
    random_bytes(b, 16);
    b[6] = (b[6] & 0x0f) | 0x40;
    b[8] = (b[8] & 0x3f) | 0x80;
    char s[40];
    snprintf(s, sizeof s, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0], b[1],
             b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return s;
}

static std::string xml_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        switch (c) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '"': o += "&quot;"; break;
            case '\'': o += "&apos;"; break;
            default: o += c;
        }
    }
    return o;
}

static std::string xml_unescape(const std::string& s) {
    static const char* const ent[][2] = {{"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&#39;", "'"}, {"&#34;", "\""}};
    std::string o;
    for (size_t i = 0; i < s.size();) {
        bool hit = false;
        if (s[i] == '&')
            for (auto& e : ent)
                if (s.compare(i, strlen(e[0]), e[0]) == 0) {
                    o += e[1];
                    i += strlen(e[0]);
                    hit = true;
                    break;
                }
        if (!hit) o += s[i++];
    }
    return o;
}

static std::string trim_xml(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

// LC_NUMERIC stays "C" (main() only sets LC_CTYPE), so both use a point as XML demands
static float parse_float(const std::string& s) { return (float)atof(s.c_str()); }

static std::string dec(float v, int digits) {
    char b[48];
    snprintf(b, sizeof b, "%.*f", digits, v);
    return b;
}

// text content of the first element with the given local name (any namespace prefix)
static std::string xml_text(const std::string& s, const std::string& local, size_t from = 0, size_t* end = nullptr) {
    size_t p = from;
    while ((p = s.find(local, p)) != std::string::npos) {
        bool start_ok = p > 0 && (s[p - 1] == ':' || s[p - 1] == '<');
        size_t q = p + local.size();
        if (start_ok && q < s.size() && (s[q] == '>' || s[q] == ' ')) {
            // make sure it is an opening tag
            size_t lt = s.rfind('<', p);
            if (lt != std::string::npos && s[lt + 1] != '/') {
                size_t gt = s.find('>', q);
                if (gt == std::string::npos) return "";
                size_t close = s.find('<', gt + 1);
                if (close == std::string::npos) return "";
                if (end) *end = close;
                return s.substr(gt + 1, close - gt - 1);
            }
        }
        p = q;
    }
    return "";
}

static std::string attr(const std::string& s, size_t tag_pos, const std::string& name) {
    size_t gt = s.find('>', tag_pos);
    size_t p = s.find(name + "=\"", tag_pos);
    if (p == std::string::npos || (gt != std::string::npos && p > gt)) return "";
    p += name.size() + 2;
    size_t q = s.find('"', p);
    return q == std::string::npos ? "" : s.substr(p, q - p);
}

using Abort = const std::atomic<bool>*;

// poll() in short slices so that a closing window does not wait for a silent camera
static int poll_abort(int fd, short ev, int timeout_ms, Abort abort) {
    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (;;) {
        if (abort && *abort) return -1;
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        const long left = timeout_ms - ((now.tv_sec - t0.tv_sec) * 1000 + (now.tv_nsec - t0.tv_nsec) / 1000000);
        if (left <= 0) return 0;
        struct pollfd pf = {fd, ev, 0};
        const int r = poll(&pf, 1, (int)(abort ? std::min(left, 100L) : left));
        if (r > 0) return 1;
        if (r < 0 && errno != EINTR) return -1;
    }
}

static int tcp_connect(const std::string& host, int port, int timeout_ms, Abort abort) {
    struct addrinfo hints{}, *res = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    char ps[16];
    snprintf(ps, sizeof ps, "%d", port);
    if (getaddrinfo(host.c_str(), ps, &hints, &res) != 0) return -1;
    int fd = -1;
    for (auto* ai = res; ai; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        if (fd < 0) continue;
        int r = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (r < 0 && errno == EINPROGRESS) {
            r = -1;
            if (poll_abort(fd, POLLOUT, timeout_ms, abort) == 1) {
                int err = 0;
                socklen_t l = sizeof err;
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &l);
                if (err == 0) r = 0;
            }
        }
        if (r == 0) {
            fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
            struct timeval tv = {timeout_ms / 1000, (timeout_ms % 1000) * 1000};
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
            break;
        }
        ::close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

static bool send_all(int fd, const char* p, size_t n) {
    while (n) {
        ssize_t r = send(fd, p, n, MSG_NOSIGNAL);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        p += r;
        n -= (size_t)r;
    }
    return true;
}

static std::string wsse_header(const std::string& user, const std::string& pw, long long offset) {
    unsigned char nonce[16];
    random_bytes(nonce, sizeof nonce);
    time_t t = time(nullptr) + offset;
    struct tm tm;
    gmtime_r(&t, &tm);
    char created[40];
    strftime(created, sizeof created, "%Y-%m-%dT%H:%M:%SZ", &tm);

    uint8_t digest[20];
    struct AVSHA* sha = av_sha_alloc();
    av_sha_init(sha, 160);
    av_sha_update(sha, nonce, sizeof nonce);
    av_sha_update(sha, (const uint8_t*)created, strlen(created));
    av_sha_update(sha, (const uint8_t*)pw.data(), pw.size());
    av_sha_final(sha, digest);
    av_free(sha);

    char d64[64], n64[64];
    av_base64_encode(d64, sizeof d64, digest, sizeof digest);
    av_base64_encode(n64, sizeof n64, nonce, sizeof nonce);

    return std::string("<s:Header><Security xmlns=\"http://docs.oasis-open.org/wss/2004/01/"
                       "oasis-200401-wss-wssecurity-secext-1.0.xsd\"><UsernameToken><Username>") +
           xml_escape(user) +
           "</Username><Password Type=\"http://docs.oasis-open.org/wss/2004/01/"
           "oasis-200401-wss-username-token-profile-1.0#PasswordDigest\">" +
           d64 +
           "</Password><Nonce EncodingType=\"http://docs.oasis-open.org/wss/2004/01/"
           "oasis-200401-wss-soap-message-security-1.0#Base64Binary\">" +
           n64 +
           "</Nonce><Created xmlns=\"http://docs.oasis-open.org/wss/2004/01/"
           "oasis-200401-wss-wssecurity-utility-1.0.xsd\">" +
           created + "</Created></UsernameToken></Security></s:Header>";
}

// POST a SOAP request; returns HTTP status (0 = network error). resp = full HTTP response.
static int soap_post(const std::string& host, int port, const std::string& body, const std::string* user,
                     const std::string* pw, long long offset, std::string& resp, int timeout_ms, Abort abort = nullptr,
                     const std::string& path = "/onvif/service") {
    std::string env = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
                      "<s:Envelope xmlns:s=\"http://www.w3.org/2003/05/soap-envelope\">";
    if (user && pw) env += wsse_header(*user, *pw, offset);
    env += "<s:Body>" + body + "</s:Body></s:Envelope>";

    resp.clear();
    int fd = tcp_connect(host, port, timeout_ms, abort);
    if (fd < 0) return 0;
    const std::string hdr = "POST " + path + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) +
                            "\r\nContent-Type: application/soap+xml; charset=utf-8\r\nContent-Length: " +
                            std::to_string(env.size()) + "\r\nConnection: close\r\n\r\n";
    if (!send_all(fd, hdr.data(), hdr.size()) || !send_all(fd, env.data(), env.size())) {
        ::close(fd);
        return 0;
    }
    char buf[8192];
    size_t want = 0;  // whole answer, once the length is known; not every server closes the connection
    while (!want || resp.size() < want) {
        if (poll_abort(fd, POLLIN, timeout_ms, abort) != 1) break;
        ssize_t r = recv(fd, buf, sizeof buf, 0);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        resp.append(buf, (size_t)r);
        if (resp.size() > (4u << 20)) break;
        const size_t body = want ? 0 : resp.find("\r\n\r\n");
        if (!want && body != std::string::npos) {
            for (size_t p = resp.find("\r\n"); p < body; p = resp.find("\r\n", p + 2))
                if (strncasecmp(resp.c_str() + p + 2, "content-length:", 15) == 0)
                    want = body + 4 + (size_t)strtoul(resp.c_str() + p + 17, nullptr, 10);
        }
    }
    ::close(fd);
    int code = 0;
    if (sscanf(resp.c_str(), "HTTP/%*s %d", &code) != 1) return 0;
    return code;
}

static long long camera_time_offset(const std::string& host, int port, Abort abort = nullptr) {
    std::string r;
    if (soap_post(host, port, "<GetSystemDateAndTime xmlns=\"http://www.onvif.org/ver10/device/wsdl\"/>", nullptr,
                  nullptr, 0, r, 3000, abort) != 200)
        return 0;
    size_t p = r.find("UTCDateTime");
    if (p == std::string::npos) return 0;
    struct tm tm{};
    tm.tm_year = atoi(xml_text(r, "Year", p).c_str()) - 1900;
    tm.tm_mon = atoi(xml_text(r, "Month", p).c_str()) - 1;
    tm.tm_mday = atoi(xml_text(r, "Day", p).c_str());
    tm.tm_hour = atoi(xml_text(r, "Hour", p).c_str());
    tm.tm_min = atoi(xml_text(r, "Minute", p).c_str());
    tm.tm_sec = atoi(xml_text(r, "Second", p).c_str());
    if (tm.tm_year < 100) return 0;
    time_t cam = timegm(&tm);
    long long off = (long long)cam - (long long)time(nullptr);
    return (off > -5 && off < 5) ? 0 : off;
}

static std::string first_profile_token(const std::string& r) {
    size_t p = 0;
    while ((p = r.find("Profiles", p)) != std::string::npos) {
        if (p > 0 && (r[p - 1] == ':' || r[p - 1] == '<') && r[p + 8] == ' ') {
            std::string t = attr(r, p, "token");
            if (!t.empty()) return t;
        }
        p += 8;
    }
    return "";
}

static std::string describe_failure(int code, const std::string& r) {
    if (code == 0) return tr("camera not reachable");
    if (code == 401 || r.find("NotAuthorized") != std::string::npos ||
        r.find("FailedAuthentication") != std::string::npos)
        return tr("login failed – check the camera account (user/password)");
    return tr("camera answered with HTTP ") + std::to_string(code);
}

bool onvif_check_login(const Camera& cam, std::string& msg) {
    long long off = camera_time_offset(cam.host, cam.onvif_port);
    std::string r;
    int code = soap_post(cam.host, cam.onvif_port, "<GetProfiles xmlns=\"http://www.onvif.org/ver10/media/wsdl\"/>",
                         &cam.user, &cam.password, off, r, 4000);
    if (code != 200) {
        msg = describe_failure(code, r);
        return false;
    }
    bool ptz = r.find("PTZConfiguration") != std::string::npos;
    msg = std::string(tr("Login OK")) + (ptz ? tr(" – pan/tilt supported") : tr(" – no pan/tilt"));
    return true;
}

// ---------------------------------------------------------------- discovery

struct Iface {
    in_addr_t addr, mask;  // network byte order
    std::string name;
};

static std::vector<Iface> ipv4_interfaces() {
    std::vector<Iface> v;
    struct ifaddrs* ifs = nullptr;
    if (getifaddrs(&ifs) != 0) return v;
    for (auto* i = ifs; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !i->ifa_netmask) continue;
        if ((i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_UP)) continue;
        std::string n = i->ifa_name;
        if (n.rfind("docker", 0) == 0 || n.rfind("veth", 0) == 0 || n.rfind("br-", 0) == 0 ||
            n.rfind("virbr", 0) == 0)
            continue;
        Iface f;
        f.addr = ((struct sockaddr_in*)i->ifa_addr)->sin_addr.s_addr;
        f.mask = ((struct sockaddr_in*)i->ifa_netmask)->sin_addr.s_addr;
        f.name = n;
        v.push_back(f);
    }
    freeifaddrs(ifs);
    return v;
}

static std::string url_decode(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
            o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else {
            o += s[i];
        }
    }
    return o;
}

static void ws_discovery(std::vector<Discovered>& out, std::mutex& m, int timeout_ms) {
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return;
    unsigned char ttl = 2;
    setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
    std::string probe =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<e:Envelope xmlns:e=\"http://www.w3.org/2003/05/soap-envelope\" "
        "xmlns:w=\"http://schemas.xmlsoap.org/ws/2004/08/addressing\" "
        "xmlns:d=\"http://schemas.xmlsoap.org/ws/2005/04/discovery\" "
        "xmlns:dn=\"http://www.onvif.org/ver10/network/wsdl\"><e:Header><w:MessageID>uuid:" +
        uuid4() +
        "</w:MessageID><w:To e:mustUnderstand=\"true\">urn:schemas-xmlsoap-org:ws:2005:04:discovery</w:To>"
        "<w:Action e:mustUnderstand=\"true\">http://schemas.xmlsoap.org/ws/2005/04/discovery/Probe</w:Action>"
        "</e:Header><e:Body><d:Probe><d:Types>dn:NetworkVideoTransmitter</d:Types></d:Probe></e:Body></e:Envelope>";
    struct sockaddr_in dst{};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(3702);
    inet_pton(AF_INET, "239.255.255.250", &dst.sin_addr);

    auto send_probe = [&] {
        auto ifs = ipv4_interfaces();
        if (ifs.empty()) {
            sendto(fd, probe.data(), probe.size(), 0, (struct sockaddr*)&dst, sizeof dst);
            return;
        }
        for (auto& i : ifs) {
            struct in_addr a;
            a.s_addr = i.addr;
            setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &a, sizeof a);
            sendto(fd, probe.data(), probe.size(), 0, (struct sockaddr*)&dst, sizeof dst);
        }
    };
    send_probe();

    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    bool resent = false;
    std::vector<char> buf(65536);
    for (;;) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long el = (now.tv_sec - t0.tv_sec) * 1000 + (now.tv_nsec - t0.tv_nsec) / 1000000;
        if (el >= timeout_ms) break;
        if (!resent && el > 600) {  // UDP may get lost – probe twice
            send_probe();
            resent = true;
        }
        struct pollfd pf = {fd, POLLIN, 0};
        if (poll(&pf, 1, 100) != 1) continue;
        ssize_t n = recv(fd, buf.data(), buf.size() - 1, 0);
        if (n <= 0) continue;
        std::string r(buf.data(), (size_t)n);
        std::string xaddrs = xml_text(r, "XAddrs");
        std::string scopes = xml_text(r, "Scopes");
        // first http://a.b.c.d[:port]/ address
        Discovered d;
        size_t p = 0;
        while ((p = xaddrs.find("http://", p)) != std::string::npos) {
            p += 7;
            size_t e = xaddrs.find_first_of("/ ", p);
            std::string hp = xaddrs.substr(p, e == std::string::npos ? std::string::npos : e - p);
            std::string h = hp;
            int port = 80;
            size_t c = hp.find(':');
            if (c != std::string::npos) {
                h = hp.substr(0, c);
                port = atoi(hp.c_str() + c + 1);
            }
            struct in_addr tmp;
            if (inet_pton(AF_INET, h.c_str(), &tmp) == 1) {
                d.host = h;
                d.onvif_port = port;
                break;
            }
        }
        if (d.host.empty()) continue;
        for (const char* key : {"/hardware/", "/name/"}) {
            size_t s = scopes.find(key);
            if (s != std::string::npos && d.model.empty()) {
                s += strlen(key);
                size_t e = scopes.find(' ', s);
                d.model = url_decode(scopes.substr(s, e == std::string::npos ? std::string::npos : e - s));
            }
        }
        std::lock_guard<std::mutex> lk(m);
        bool dup = false;
        for (auto& o : out)
            if (o.host == d.host) {
                dup = true;
                if (o.model.empty()) o.model = d.model;
            }
        if (!dup) out.push_back(d);
    }
    ::close(fd);
}

// Fallback when multicast is blocked: try TCP 2020 on every host of the local /24 networks
static void tcp_sweep(std::vector<Discovered>& out, std::mutex& m) {
    const int port = 2020;
    std::vector<std::string> candidates;
    for (auto& i : ipv4_interfaces()) {
        uint32_t ip = ntohl(i.addr), mask = ntohl(i.mask);
        if (__builtin_popcount(mask) < 24) mask = 0xFFFFFF00u;
        uint32_t net = ip & mask, bc = net | ~mask;
        if (bc - net > 256) continue;
        std::vector<std::pair<int, uint32_t>> socks;
        for (uint32_t h = net + 1; h < bc; h++) {
            if (h == ip) continue;
            int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
            if (fd < 0) break;
            struct sockaddr_in a{};
            a.sin_family = AF_INET;
            a.sin_port = htons(port);
            a.sin_addr.s_addr = htonl(h);
            int r = connect(fd, (struct sockaddr*)&a, sizeof a);
            if (r == 0 || errno == EINPROGRESS) socks.push_back({fd, h});
            else ::close(fd);
        }
        std::vector<struct pollfd> pfs;
        for (auto& s : socks) pfs.push_back({s.first, POLLOUT, 0});
        struct timespec t0;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        std::vector<bool> done(socks.size(), false);
        size_t remaining = socks.size();
        while (remaining > 0) {
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC, &now);
            long el = (now.tv_sec - t0.tv_sec) * 1000 + (now.tv_nsec - t0.tv_nsec) / 1000000;
            if (el >= 900) break;
            if (poll(pfs.data(), pfs.size(), (int)(900 - el)) <= 0) break;
            for (size_t k = 0; k < pfs.size(); k++) {
                if (done[k] || !pfs[k].revents) continue;
                done[k] = true;
                remaining--;
                int err = 1;
                socklen_t l = sizeof err;
                getsockopt(pfs[k].fd, SOL_SOCKET, SO_ERROR, &err, &l);
                if (err == 0) {
                    char s[INET_ADDRSTRLEN];
                    struct in_addr a;
                    a.s_addr = htonl(socks[k].second);
                    inet_ntop(AF_INET, &a, s, sizeof s);
                    candidates.push_back(s);
                }
                pfs[k].fd = -pfs[k].fd - 1;  // ignore from now on
            }
        }
        for (auto& s : socks) ::close(s.first);
    }
    for (auto& h : candidates) {
        {
            std::lock_guard<std::mutex> lk(m);
            bool known = false;
            for (auto& o : out) known |= o.host == h;
            if (known) continue;
        }
        std::string r;
        if (soap_post(h, port, "<GetSystemDateAndTime xmlns=\"http://www.onvif.org/ver10/device/wsdl\"/>", nullptr,
                      nullptr, 0, r, 1500) == 200 &&
            r.find("GetSystemDateAndTimeResponse") != std::string::npos) {
            std::lock_guard<std::mutex> lk(m);
            bool known = false;
            for (auto& o : out) known |= o.host == h;
            if (!known) out.push_back({h, port, ""});
        }
    }
}

std::vector<Discovered> onvif_discover(int timeout_ms) {
    std::vector<Discovered> out;
    std::mutex m;
    std::thread sweep([&] { tcp_sweep(out, m); });
    ws_discovery(out, m, timeout_ms);
    sweep.join();
    std::sort(out.begin(), out.end(), [](const Discovered& a, const Discovered& b) {
        struct in_addr x{}, y{};
        inet_pton(AF_INET, a.host.c_str(), &x);
        inet_pton(AF_INET, b.host.c_str(), &y);
        return ntohl(x.s_addr) < ntohl(y.s_addr);
    });
    return out;
}

// ------------------------------------------------------------------- events

static long long mono_s() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec;
}

bool onvif_motion_in(const std::string& r) {
    // <tt:Data><tt:SimpleItem Name="IsMotion" Value="true"/></tt:Data>; tampering is not motion
    size_t p = 0;
    while ((p = r.find("SimpleItem", p)) != std::string::npos) {
        const std::string n = attr(r, p, "Name"), v = attr(r, p, "Value");
        p += 10;
        if (v != "true" && v != "1") continue;
        if (n == "State" || (n.compare(0, 2, "Is") == 0 && n != "IsTamper")) return true;
    }
    return false;
}

int EventSub::post(const std::string& body, std::string& resp, int timeout_ms, bool event_url) {
    return soap_post(cam_.host, event_url ? port_ : cam_.onvif_port, body, &cam_.user, &cam_.password, offset_, resp, timeout_ms,
                     &quit_, event_url ? path_ : "/onvif/service");
}

static constexpr int kSubscription = 600;  // seconds

EventSub::Result EventSub::open(std::string& err) {
    close();
    offset_ = camera_time_offset(cam_.host, cam_.onvif_port, &quit_);
    std::string r;
    const int code = post("<CreatePullPointSubscription xmlns=\"http://www.onvif.org/ver10/events/wsdl\"><InitialTerminationTime>PT" +
                              std::to_string(kSubscription) + "S</InitialTerminationTime></CreatePullPointSubscription>",
                          r, 5000, false);
    if (code != 200) {
        err = describe_failure(code, r);
        if (code == 0) return Result::Failed;
        if (code == 401 || r.find("NotAuthorized") != std::string::npos || r.find("FailedAuthentication") != std::string::npos)
            return Result::LoginFailed;
        for (const char* t : {"ActionNotSupported", "NotImplemented", "not implemented", "OptionalActionNotImplemented"})
            if (r.find(t) != std::string::npos) return Result::Unsupported;
        return code == 404 || code == 405 ? Result::Unsupported : Result::Failed;
    }
    // The camera names an address of its own, often on another port. Only the port and the path
    // are used: the login never goes to a different host.
    std::string url = xml_text(r, "Address", std::min(r.find("SubscriptionReference"), r.size()));
    url = trim_xml(url);
    port_ = cam_.onvif_port;
    path_ = "/onvif/service";
    if (url.compare(0, 7, "http://") == 0) {
        const size_t slash = url.find('/', 7);
        const std::string hp = url.substr(7, slash == std::string::npos ? std::string::npos : slash - 7);
        const size_t colon = hp.rfind(':');
        const std::string host = hp.substr(0, colon == std::string::npos || hp.find(']', colon) != std::string::npos ? std::string::npos : colon);
        struct in_addr a, b;
        if (inet_pton(AF_INET, host.c_str(), &a) == 1 && inet_pton(AF_INET, cam_.host.c_str(), &b) == 1 && a.s_addr != b.s_addr) {
            err = tr("the camera named a foreign address for events");
            return Result::Failed;
        }
        port_ = 80;
        if (host.size() < hp.size()) port_ = atoi(hp.c_str() + host.size() + 1);
        if (port_ < 1 || port_ > 65535) port_ = cam_.onvif_port;
        if (slash != std::string::npos) path_ = url.substr(slash);
        for (char& c : path_)
            if ((unsigned char)c <= ' ') c = '_';
    }
    open_ = true;
    renew_at_ = mono_s() + kSubscription / 2;
    return Result::Ok;
}

EventSub::Result EventSub::pull(bool& motion, std::string& err) {
    motion = false;
    std::string r;
    if (mono_s() >= renew_at_) {
        if (post("<Renew xmlns=\"http://docs.oasis-open.org/wsn/b-2\"><TerminationTime>PT" + std::to_string(kSubscription) +
                     "S</TerminationTime></Renew>",
                 r, 5000, true) != 200) {
            // not every camera can renew: subscribe again
            const Result o = open(err);
            if (o != Result::Ok) return o;
        }
        renew_at_ = mono_s() + kSubscription / 2;
    }
    // Tapo cameras ignore the timeout and answer after about 20 s when nothing happens.
    const int code = post("<PullMessages xmlns=\"http://www.onvif.org/ver10/events/wsdl\"><Timeout>PT10S</Timeout>"
                          "<MessageLimit>20</MessageLimit></PullMessages>",
                          r, 35000, true);
    if (code != 200) {
        err = describe_failure(code, r);
        return Result::Failed;
    }
    motion = onvif_motion_in(r);
    return Result::Ok;
}

void EventSub::close() {
    if (!open_) return;
    open_ = false;
    std::string r;  // cameras allow only a few subscriptions; do not leave this one behind
    soap_post(cam_.host, port_, "<Unsubscribe xmlns=\"http://docs.oasis-open.org/wsn/b-2\"/>", &cam_.user, &cam_.password, offset_, r,
              800, nullptr, path_);
}

// ---------------------------------------------------------------------- PTZ

void Ptz::open(const Camera& cam) {
    close();
    cam_ = cam;
    {
        std::lock_guard<std::mutex> lk(mx_);
        quit_ = false;
        done_ = false;
        has_cmd_ = false;
        edits_.clear();
        results_.clear();
        busy_ = false;
        ok_ = false;
        msg_ = tr("Pan/tilt: connecting…");
        presets_.clear();
    }
    inited_ = false;
    moving_ = false;
    th_ = std::thread(&Ptz::run, this);
}

void Ptz::request_close() {
    {
        std::lock_guard<std::mutex> lk(mx_);
        quit_ = true;
    }
    cv_.notify_all();
}

void Ptz::close() {
    if (!th_.joinable()) return;
    request_close();
    th_.join();
}

void Ptz::move(float x, float y) {
    if (!th_.joinable()) return;
    {
        std::lock_guard<std::mutex> lk(mx_);
        cmd_ = Cmd();
        cmd_.kind = (x == 0 && y == 0) ? Cmd::Stop : Cmd::Move;
        cmd_.x = x;
        cmd_.y = y;
        has_cmd_ = true;
    }
    cv_.notify_all();
}

void Ptz::goto_preset(int index) {
    if (!th_.joinable()) return;
    {
        std::lock_guard<std::mutex> lk(mx_);
        cmd_ = Cmd();
        cmd_.kind = Cmd::Preset;
        cmd_.index = index;
        has_cmd_ = true;
    }
    cv_.notify_all();
}

void Ptz::push_edit(Cmd c) {
    if (!th_.joinable()) return;
    {
        std::lock_guard<std::mutex> lk(mx_);
        edits_.push_back(std::move(c));
        busy_ = true;
    }
    cv_.notify_all();
}

void Ptz::save_preset(const std::string& name) {
    Cmd c;
    c.kind = Cmd::Save;
    c.name = name;
    push_edit(c);
}

void Ptz::overwrite_preset(const std::string& token) {
    Cmd c;
    c.kind = Cmd::Overwrite;
    c.token = token;
    push_edit(c);
}

void Ptz::rename_preset(const std::string& token, const std::string& name) {
    Cmd c;
    c.kind = Cmd::Rename;
    c.token = token;
    c.name = name;
    push_edit(c);
}

void Ptz::remove_preset(const std::string& token) {
    Cmd c;
    c.kind = Cmd::Remove;
    c.token = token;
    push_edit(c);
}

bool Ptz::take_result(std::string& m) {
    std::lock_guard<std::mutex> lk(mx_);
    if (results_.empty()) return false;
    m = results_.front();
    results_.pop_front();
    return true;
}

bool Ptz::busy() {
    std::lock_guard<std::mutex> lk(mx_);
    return busy_;
}

bool Ptz::available() {
    std::lock_guard<std::mutex> lk(mx_);
    return ok_;
}

std::vector<PresetInfo> Ptz::presets() {
    std::lock_guard<std::mutex> lk(mx_);
    return presets_;
}

std::string Ptz::message() {
    std::lock_guard<std::mutex> lk(mx_);
    return msg_;
}

void Ptz::set_msg(const std::string& m) {
    std::lock_guard<std::mutex> lk(mx_);
    msg_ = m;
}

bool Ptz::call(const std::string& body, std::string& resp, int timeout_ms) {
    int code = soap_post(cam_.host, cam_.onvif_port, body, &cam_.user, &cam_.password, offset_, resp, timeout_ms, &quit_);
    if (code != 200) {
        if (quit_) return false;
        set_msg(tr("Pan/tilt: ") + describe_failure(code, resp));
        logf("ONVIF request failed (HTTP %d)", code);
        return false;
    }
    return true;
}

static std::string ptz_req(const char* name, const std::string& profile, const std::string& body = "") {
    return std::string("<") + name + " xmlns=\"http://www.onvif.org/ver20/ptz/wsdl\"><ProfileToken>" + xml_escape(profile) +
           "</ProfileToken>" + body + "</" + name + ">";
}

static bool pan_tilt_at(const std::string& r, size_t from, size_t to, float& x, float& y) {
    const size_t p = r.find("PanTilt ", from);
    if (p == std::string::npos || p >= to) return false;
    const std::string sx = attr(r, p, "x"), sy = attr(r, p, "y");
    if (sx.empty() || sy.empty()) return false;
    x = parse_float(sx);
    y = parse_float(sy);
    return true;
}

bool Ptz::load_presets(std::vector<PresetInfo>& out) {
    out.clear();
    std::string r;
    if (!call(ptz_req("GetPresets", profile_), r)) return false;
    size_t p = 0;
    while ((p = r.find("Preset ", p)) != std::string::npos) {
        if (p > 0 && (r[p - 1] == ':' || r[p - 1] == '<')) {
            size_t end = r.find("Preset>", p);
            if (end == std::string::npos) end = r.size();
            PresetInfo i;
            i.token = attr(r, p, "token");
            const std::string one = r.substr(p, end - p);
            i.name = xml_unescape(xml_text(one, "Name"));
            i.has_pos = pan_tilt_at(r, p, end, i.x, i.y);
            if (!i.token.empty()) {
                if (i.name.empty()) i.name = tr("Preset ") + i.token;
                out.push_back(i);
            }
        }
        p += 7;
    }
    return true;
}

bool Ptz::position(float& x, float& y) {
    std::string r;
    return call(ptz_req("GetStatus", profile_), r) && pan_tilt_at(r, 0, r.size(), x, y);
}

bool Ptz::init() {
    offset_ = camera_time_offset(cam_.host, cam_.onvif_port, &quit_);
    std::string r;
    if (!call("<GetProfiles xmlns=\"http://www.onvif.org/ver10/media/wsdl\"/>", r)) return false;
    profile_ = first_profile_token(r);
    if (profile_.empty()) {
        set_msg(tr("Pan/tilt: no media profile found"));
        return false;
    }
    inited_ = true;
    if (r.find("PTZConfiguration") == std::string::npos) {
        set_msg(tr("This camera has no pan/tilt"));
        return true;
    }
    std::vector<PresetInfo> list;
    load_presets(list);
    std::lock_guard<std::mutex> lk(mx_);
    ok_ = true;
    msg_.clear();
    presets_ = list;
    logf("pan/tilt ready (%zu presets)", list.size());
    return true;
}

bool Ptz::pause(int ms) {
    for (int i = 0; i < ms / 50 && !quit_; i++) usleep(50000);
    return !quit_;
}

static bool near(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }

// SetPreset with an existing token also overwrites the stored position with the current one.
// So: go there first, make sure the camera has arrived, save under the new name, compare.
void Ptz::rename(const Cmd& c) {
    auto result = [&](const std::string& m) {
        std::lock_guard<std::mutex> lk(mx_);
        results_.push_back(m);
    };
    std::vector<PresetInfo> list;
    const PresetInfo* old = nullptr;
    if (load_presets(list))
        for (auto& i : list)
            if (i.token == c.token) old = &i;
    float sx = 0, sy = 0, x = 0, y = 0;
    if (!old || !old->has_pos || !position(sx, sy)) {
        result(tr("Not renamed: the camera does not report the saved position, so it could not be protected."));
        return;
    }
    const PresetInfo before = *old;
    std::string r;
    bool there = call(ptz_req("GotoPreset", profile_, "<PresetToken>" + xml_escape(c.token) + "</PresetToken>"), r);
    if (there) {
        // Tapo cameras report the target right away; give the motor the time for the distance
        float dist = std::max(before.x > sx ? before.x - sx : sx - before.x, before.y > sy ? before.y - sy : sy - before.y);
        // still under way from an earlier move: the reported start is not where the camera is
        if (std::chrono::steady_clock::now() - last_move_ < std::chrono::seconds(16)) dist = 2;
        there = false;
        if (pause(1500 + (int)(dist * 7000)))
            for (int i = 0; i < 20 && !there && !quit_; i++) {
                there = position(x, y) && near(x, before.x) && near(y, before.y);
                if (!there) pause(500);
            }
    }
    bool ok = false, kept = false;
    if (there && !quit_) {
        ok = call(ptz_req("SetPreset", profile_, "<PresetName>" + xml_escape(c.name) + "</PresetName><PresetToken>" + xml_escape(c.token) +
                                                     "</PresetToken>"),
                  r);
        if (ok && load_presets(list))
            for (auto& i : list)
                if (i.token == c.token) kept = i.has_pos && near(i.x, before.x) && near(i.y, before.y);
    }
    // back to where the user was looking
    char v[200];
    snprintf(v, sizeof v, "<Position><PanTilt xmlns=\"http://www.onvif.org/ver10/schema\" x=\"%s\" y=\"%s\"/></Position>",
             dec(sx, 6).c_str(), dec(sy, 6).c_str());
    // also when the camera is being closed: do not leave it at the preset
    soap_post(cam_.host, cam_.onvif_port, ptz_req("AbsoluteMove", profile_, v), &cam_.user, &cam_.password, offset_, r, 2000);
    last_move_ = std::chrono::steady_clock::now();
    if (!there) result(tr("Not renamed: the camera did not reach the position."));
    else if (!ok) result(tr("The camera refused the change."));
    else if (!kept) result(tr("Renamed, but the saved position could not be confirmed. Please check it."));
    else result(tr("Position renamed"));
}

void Ptz::edit(const Cmd& c) {
    std::string r, done, name = c.name;
    bool ok = false;
    const std::string tok = "<PresetToken>" + xml_escape(c.token) + "</PresetToken>";
    switch (c.kind) {
        case Cmd::Rename: rename(c); break;
        case Cmd::Save:
            ok = call(ptz_req("SetPreset", profile_, "<PresetName>" + xml_escape(name) + "</PresetName>"), r);
            done = tr("Position saved");
            break;
        case Cmd::Overwrite: {
            {
                std::lock_guard<std::mutex> lk(mx_);
                for (auto& i : presets_)
                    if (i.token == c.token) name = i.name;
            }
            ok = call(ptz_req("SetPreset", profile_, "<PresetName>" + xml_escape(name) + "</PresetName>" + tok), r);
            done = tr("Position updated");
            break;
        }
        default:
            ok = call(ptz_req("RemovePreset", profile_, tok), r);
            done = tr("Position deleted");
            break;
    }
    std::vector<PresetInfo> list;
    const bool fresh = load_presets(list);
    std::lock_guard<std::mutex> lk(mx_);
    if (fresh) {
        presets_ = list;
        msg_.clear();
    }
    if (c.kind != Cmd::Rename) results_.push_back(ok ? done : trs("The camera refused the change."));
}

void Ptz::run() {
    init();
    for (;;) {
        Cmd c;
        bool is_edit = false;
        {
            std::unique_lock<std::mutex> lk(mx_);
            busy_ = !edits_.empty();
            cv_.wait(lk, [&] { return quit_ || has_cmd_ || !edits_.empty(); });
            if (quit_) break;
            if (has_cmd_) {
                c = cmd_;
                has_cmd_ = false;
            } else {
                c = edits_.front();
                edits_.pop_front();
                is_edit = busy_ = true;
            }
        }
        if ((!inited_ && !init()) || !available()) {
            if (is_edit) {
                std::lock_guard<std::mutex> lk(mx_);
                results_.push_back(tr("Pan/tilt not available"));
            }
            continue;
        }
        if (is_edit) {
            edit(c);
            continue;
        }
        std::string r;
        switch (c.kind) {
            case Cmd::Move:
                last_move_ = std::chrono::steady_clock::now();
                moving_ = true;  // before the call: it may reach the camera even if the answer does not reach us
                call(ptz_req("ContinuousMove", profile_,
                             "<Velocity><PanTilt xmlns=\"http://www.onvif.org/ver10/schema\" x=\"" + dec(c.x, 2) + "\" y=\"" +
                                 dec(c.y, 2) + "\"/></Velocity>"),
                     r);
                break;
            case Cmd::Stop:
                last_move_ = std::chrono::steady_clock::now();
                // while it has not worked, moving_ stays set and the thread tries again when it ends
                for (int i = 0; i < 3 && !quit_; i++) {
                    if (call(ptz_req("Stop", profile_, "<PanTilt>true</PanTilt><Zoom>false</Zoom>"), r)) {
                        moving_ = false;
                        break;
                    }
                    std::unique_lock<std::mutex> lk(mx_);
                    if (cv_.wait_for(lk, std::chrono::milliseconds(300), [&] { return quit_ || has_cmd_; })) break;
                }
                break;
            case Cmd::Preset: {
                std::string tok;
                {
                    std::lock_guard<std::mutex> lk(mx_);
                    if (c.index >= 0 && c.index < (int)presets_.size()) tok = presets_[c.index].token;
                }
                last_move_ = std::chrono::steady_clock::now();
                if (!tok.empty()) call(ptz_req("GotoPreset", profile_, "<PresetToken>" + xml_escape(tok) + "</PresetToken>"), r);
                break;
            }
            default: break;
        }
    }
    if (moving_ && inited_) {  // never leave the camera spinning
        std::string r;
        soap_post(cam_.host, cam_.onvif_port, ptz_req("Stop", profile_, "<PanTilt>true</PanTilt><Zoom>false</Zoom>"), &cam_.user,
                  &cam_.password, offset_, r, 2000);
    }
    done_ = true;
}
