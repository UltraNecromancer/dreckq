// 📡 Trading signals: https://194-242-56-10.sslip.io/m/gh
/* ws.cpp — WebSocket handshake + frame codec (RFC 6455). See ws.h. */
#include "ws.h"
#include "net.h"
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>

namespace {

/* ---------------- SHA-1 ---------------- */
uint32_t rotl(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
void sha1(const unsigned char* msg, size_t len, unsigned char out[20]) {
    uint32_t h0=0x67452301,h1=0xEFCDAB89,h2=0x98BADCFE,h3=0x10325476,h4=0xC3D2E1F0;
    std::vector<unsigned char> m(msg, msg + len);
    uint64_t bits = (uint64_t)len * 8;
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0x00);
    for (int i = 7; i >= 0; --i) m.push_back((unsigned char)((bits >> (i * 8)) & 0xFF));
    for (size_t off = 0; off < m.size(); off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i)
            w[i] = (m[off+4*i]<<24)|(m[off+4*i+1]<<16)|(m[off+4*i+2]<<8)|(m[off+4*i+3]);
        for (int i = 16; i < 80; ++i) w[i] = rotl(w[i-3]^w[i-8]^w[i-14]^w[i-16], 1);
        uint32_t a=h0,b=h1,c=h2,d=h3,e=h4;
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20)      { f=(b&c)|((~b)&d);      k=0x5A827999; }
            else if (i < 40) { f=b^c^d;               k=0x6ED9EBA1; }
            else if (i < 60) { f=(b&c)|(b&d)|(c&d);   k=0x8F1BBCDC; }
            else             { f=b^c^d;               k=0xCA62C1D6; }
            uint32_t t = rotl(a,5) + f + e + k + w[i];
            e=d; d=c; c=rotl(b,30); b=a; a=t;
        }
        h0+=a; h1+=b; h2+=c; h3+=d; h4+=e;
    }
    uint32_t hh[5]={h0,h1,h2,h3,h4};
    for (int i = 0; i < 5; ++i) { out[4*i]=hh[i]>>24; out[4*i+1]=hh[i]>>16; out[4*i+2]=hh[i]>>8; out[4*i+3]=hh[i]; }
}

/* ---------------- base64 ---------------- */
std::string b64(const unsigned char* d, size_t n) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = d[i] << 16;
        if (i+1 < n) v |= d[i+1] << 8;
        if (i+2 < n) v |= d[i+2];
        o += T[(v>>18)&0x3F]; o += T[(v>>12)&0x3F];
        o += (i+1 < n) ? T[(v>>6)&0x3F] : '=';
        o += (i+2 < n) ? T[v&0x3F] : '=';
    }
    return o;
}

const char* WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

std::string readHttpHeaders(int fd) {   /* read until CRLFCRLF */
    std::string s; char c;
    while (s.find("\r\n\r\n") == std::string::npos) {
        if (!net_read_exact(fd, &c, 1)) return "";
        s += c;
        if (s.size() > 8192) break;
    }
    return s;
}
std::string headerValue(const std::string& hdrs, const std::string& key) {
    size_t p = hdrs.find(key);
    if (p == std::string::npos) return "";
    p += key.size();
    while (p < hdrs.size() && (hdrs[p]==' '||hdrs[p]==':')) ++p;
    size_t e = hdrs.find("\r\n", p);
    return hdrs.substr(p, e == std::string::npos ? std::string::npos : e - p);
}

void seedOnce() { static bool s=false; if(!s){ std::srand((unsigned)std::time(0)^0x77); s=true; } }

} /* anonymous namespace */

namespace ws {

std::string acceptHandshake(int fd) {
    std::string hdrs = readHttpHeaders(fd);
    if (hdrs.empty()) return "";
    /* path from "GET <path> HTTP/1.1" */
    std::string path;
    size_t g = hdrs.find("GET ");
    if (g != std::string::npos) { size_t s = g+4, e = hdrs.find(' ', s); path = hdrs.substr(s, e-s); }
    std::string key = headerValue(hdrs, "Sec-WebSocket-Key");
    if (key.empty()) return "";
    std::string accept_in = key + WS_GUID;
    unsigned char dig[20]; sha1((const unsigned char*)accept_in.data(), accept_in.size(), dig);
    std::string accept = b64(dig, 20);
    std::string resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                       "Connection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n";
    if (!net_write_all(fd, resp.data(), resp.size())) return "";
    return path;
}

bool connectHandshake(int fd, const std::string& host, const std::string& path) {
    seedOnce();
    unsigned char raw[16]; for (int i = 0; i < 16; ++i) raw[i] = (unsigned char)(std::rand() & 0xFF);
    std::string key = b64(raw, 16);
    std::string req = "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nUpgrade: websocket\r\n"
                      "Connection: Upgrade\r\nSec-WebSocket-Key: " + key +
                      "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    if (!net_write_all(fd, req.data(), req.size())) return false;
    std::string resp = readHttpHeaders(fd);
    return resp.find("101") != std::string::npos;
}

bool sendText(int fd, const std::string& msg, bool mask) {
    std::vector<unsigned char> f;
    f.push_back(0x81);                                  /* FIN + text opcode */
    size_t n = msg.size();
    unsigned char m0 = mask ? 0x80 : 0x00;
    if (n < 126) f.push_back(m0 | (unsigned char)n);
    else if (n < 65536) { f.push_back(m0 | 126); f.push_back((n>>8)&0xFF); f.push_back(n&0xFF); }
    else { f.push_back(m0 | 127); for (int i = 7; i >= 0; --i) f.push_back((n>>(i*8))&0xFF); }
    unsigned char key[4] = {0,0,0,0};
    if (mask) { seedOnce(); for (int i=0;i<4;++i){ key[i]=(unsigned char)(std::rand()&0xFF); f.push_back(key[i]); } }
    for (size_t i = 0; i < n; ++i) f.push_back(mask ? (msg[i]^key[i%4]) : (unsigned char)msg[i]);
    return net_write_all(fd, (const char*)f.data(), f.size());
}

bool recvText(int fd, std::string& msg) {
    for (;;) {
        unsigned char b[2];
        if (!net_read_exact(fd, (char*)b, 2)) return false;
        int opcode = b[0] & 0x0F;
        bool masked = (b[1] & 0x80) != 0;
        uint64_t len = b[1] & 0x7F;
        if (len == 126) { unsigned char e[2]; if(!net_read_exact(fd,(char*)e,2))return false; len=(e[0]<<8)|e[1]; }
        else if (len == 127) { unsigned char e[8]; if(!net_read_exact(fd,(char*)e,8))return false; len=0; for(int i=0;i<8;++i)len=(len<<8)|e[i]; }
        unsigned char key[4]={0,0,0,0};
        if (masked && !net_read_exact(fd,(char*)key,4)) return false;
        std::string payload; payload.resize((size_t)len);
        if (len && !net_read_exact(fd, &payload[0], len)) return false;
        if (masked) for (size_t i = 0; i < payload.size(); ++i) payload[i] ^= key[i%4];
        if (opcode == 0x8) return false;                /* close */
        if (opcode == 0x1 || opcode == 0x2) { msg = payload; return true; }  /* text/binary */
        /* ping/pong/continuation -> ignore, read the next frame */
    }
}

} /* namespace ws */
