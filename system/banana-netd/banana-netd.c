// banana-netd: Wi-Fi for BananaOS's Buildroot images, event-driven, in place of the polling wifi script.
//
// One process owns wpa_supplicant (its child, driven over its control socket) and udhcpc (its child, the image's
// default.script), and sleeps in poll() until something happens: a netlink message (wlan0 appearing or going, an
// address coming or going), a wpa_supplicant event, a child leaving, a command on its socket. Nothing is polled
// while idle, so a handheld with Wi-Fi connected and nobody asking costs no wakeups at all.
//
//   banana-netd [-f]          run in the foreground (logs on stderr)
//   banana-netd -d            start in the background and return once the socket answers (logs to syslog)
//   banana-netd ping          exit 0 when a daemon answers (within 2 s)
//   banana-netd alive         exit 0 when a daemon runs (holds its lock), answering or not: what the scripts go by
//   banana-netd ctl <cmd>     send a command, print the answer, exit with its status:
//       up | down | restart | reload | scan | status     as /usr/libexec/banana/wifi's (the same output)
//       sleep [unload] | wake                            sleep.d/10-wifi's: a clean disconnect / a fast reconnect
//       state                                            the daemon's own view (also /run/banana/wifi-state)
//
// What it fixes over the script: wlan0 is waited for as long as it takes (RTM_NEWLINK, not a 5 s loop), so a late
// ath12k still connects (docs/review SYS-05); the networks of banana/wifi.conf reach wpa_supplicant over its control
// socket with the SSID always as hex, whatever bytes it holds; DHCP is renewed rather than restarted after a short
// drop or a sleep; wpa_supplicant and udhcpc are restarted with a backoff when they die.
//
// The paths come from the environment, so the host tests run it against a fake wpa_supplicant and fake netlink:
// BANANA_NETD_IFACE (wlan0), _RUN (/run/banana), _CTRL (/run/wpa_supplicant), _CONF (/data/banana/wifi.conf),
// _WPA (wpa_supplicant), _DHCP (udhcpc), _DHCP_SCRIPT (/usr/share/udhcpc/default.script), _ONLINE (the hook once
// an address came: "/usr/libexec/banana/wifi online"), _SYSNET (/sys/class/net), _FAKE_NETLINK (a datagram socket
// path that takes rtnetlink messages instead of the kernel's), _DHCP_GRACE (ms, 10000), _RECONNECT (ms, 5000),
// _NL_RCVBUF (the netlink socket's receive buffer, bytes: the tests make it small so the kernel drops messages).
//
// Every client call is bounded: 2 s to connect and 2 s for each part of the answer. A command that waits for the
// radio (up, scan, down) is sent a "." every second meanwhile, which the client skips. sleep, wake, restart and
// reload are answered at once and their work done after, so the sleep hook never waits on wpa_supplicant.
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

// ---- configuration ----------------------------------------------------------------------------------------------
static const char *IFACE, *RUN, *CTRL, *CONF, *WPA, *DHCP, *DHCP_SCRIPT, *ONLINE, *SYSNET, *FAKE_NL;
static int GRACE_MS, RECON_MS, NL_RCVBUF;
static char P_sock[108], P_lock[108], P_pid[108], P_wpapid[108], P_dhcppid[108], P_wpaconf[108], P_state[108],
	P_rq[108], P_ev[108], P_ctrl[108], P_link[108];	// (a socket path's length at most)

static const char *env(const char *k, const char *d)
{
	const char *v = getenv(k);
	return v && *v ? v : d;
}

// 0: a path that doesn't fit a socket address (108 bytes), or an interface name that isn't one: refused rather than
// cut short (a truncated run directory once had the daemon listen on ".../ru" and every client say "not running")
static int config(void)
{
	IFACE = env("BANANA_NETD_IFACE", "wlan0");
	RUN = env("BANANA_NETD_RUN", "/run/banana");
	CTRL = env("BANANA_NETD_CTRL", "/run/wpa_supplicant");
	CONF = env("BANANA_NETD_CONF", "/data/banana/wifi.conf");
	WPA = env("BANANA_NETD_WPA", "wpa_supplicant");
	DHCP = env("BANANA_NETD_DHCP", "udhcpc");
	DHCP_SCRIPT = env("BANANA_NETD_DHCP_SCRIPT", "/usr/share/udhcpc/default.script");
	ONLINE = env("BANANA_NETD_ONLINE", "/usr/libexec/banana/wifi online");
	SYSNET = env("BANANA_NETD_SYSNET", "/sys/class/net");
	FAKE_NL = getenv("BANANA_NETD_FAKE_NETLINK");
	GRACE_MS = atoi(env("BANANA_NETD_DHCP_GRACE", "10000"));
	RECON_MS = atoi(env("BANANA_NETD_RECONNECT", "5000"));
	NL_RCVBUF = atoi(env("BANANA_NETD_NL_RCVBUF", "0"));
	int bad = strlen(IFACE) >= IFNAMSIZ || strchr(IFACE, '/') || (FAKE_NL && strlen(FAKE_NL) >= sizeof P_sock);
#define P(b, ...) bad |= snprintf(b, sizeof b, __VA_ARGS__) >= (int)sizeof b
	P(P_sock, "%s/netd.sock", RUN);
	P(P_lock, "%s/netd.lock", RUN);
	P(P_pid, "%s/netd.pid", RUN);
	P(P_wpapid, "%s/wpa.pid", RUN);	// as the script wrote them: sleep.d and wifi test read them
	P(P_dhcppid, "%s/udhcpc.pid", RUN);
	P(P_wpaconf, "%s/wpa.conf", RUN);
	P(P_state, "%s/wifi-state", RUN);
	P(P_rq, "%s/netd-wpa-rq", RUN);
	P(P_ev, "%s/netd-wpa-ev", RUN);
	P(P_ctrl, "%s/%s", CTRL, IFACE);
	P(P_link, "%s/%s", SYSNET, IFACE);
#undef P
	return !bad;
}

// ---- small things -----------------------------------------------------------------------------------------------
static int use_syslog, foreground;
static sigset_t oldmask;

static void lg(const char *fmt, ...)
{
	va_list a;
	va_start(a, fmt);
	if (use_syslog) vsyslog(LOG_INFO, fmt, a);
	else { fputs("banana-netd: ", stderr); vfprintf(stderr, fmt, a); fputc('\n', stderr); }
	va_end(a);
}

static long long now;
static long long now_ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static void write_file(const char *path, const char *text)
{
	char tmp[300];
	snprintf(tmp, sizeof tmp, "%s.new", path);
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd < 0) return;
	size_t n = strlen(text);
	int ok = write(fd, text, n) == (ssize_t)n;
	close(fd);
	if (!ok || rename(tmp, path) < 0) unlink(tmp);
}

static void write_pid(const char *path, pid_t p)
{
	char b[32];
	snprintf(b, sizeof b, "%d\n", (int)p);
	write_file(path, b);
}

static pid_t read_pid(const char *path)
{
	FILE *f = fopen(path, "re");
	int p = 0;
	if (f) { if (fscanf(f, "%d", &p) != 1) p = 0; fclose(f); }
	return p;
}

static pid_t spawn(const char *path, char *const argv[])
{
	pid_t p = fork();
	if (p == 0)
	{
		sigprocmask(SIG_SETMASK, &oldmask, NULL);
		signal(SIGPIPE, SIG_DFL);
		int nul = open("/dev/null", O_RDWR);
		if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); if (!foreground) dup2(nul, 2); }
		setsid();
		execvp(path, argv);
		_exit(127);
	}
	if (p < 0) lg("fork: %s", strerror(errno));
	return p;
}

// wlan0 up or down (wpa_supplicant brings it up too; the script did both). Not against fake netlink: the host's own
// wlan0 would go down under a test.
static void if_updown(int up)
{
	if (FAKE_NL) return;
	int s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	struct ifreq r;
	memset(&r, 0, sizeof r);
	strncpy(r.ifr_name, IFACE, IFNAMSIZ - 1);
	if (s >= 0 && ioctl(s, SIOCGIFFLAGS, &r) == 0)
	{
		if (up) r.ifr_flags |= IFF_UP; else r.ifr_flags &= ~IFF_UP;
		ioctl(s, SIOCSIFFLAGS, &r);
	}
	if (s >= 0) close(s);
}

// ---- state ------------------------------------------------------------------------------------------------------
enum { W_STOPPED, W_STARTING, W_RUNNING, W_STOPPING };
static const char *wnames[] = { "stopped", "starting", "running", "stopping" };
static int desired, asleep, sleep_unload, link_present, ifindex;
static int wst = W_STOPPED, wpa_fails;
static pid_t wpa_pid;
static long long wpa_deadline, wpa_retry_at, probe_at;
static int rq_fd = -1, ev_fd = -1, wpa_hung;
static int connected, have_ip, online_done;
static char cur_ssid[160], err[32], err_ssid[160];
static pid_t dhcp_pid;
static int dhcp_fails;
static long long dhcp_grace, dhcp_retry_at;
static int select_id = -1;
static long long select_deadline;
static int scan_pending;
static long long scan_deadline;
static int recon_step;
static long long recon_at;
static long long t_mark;	// when wlan0 appeared or the handheld woke: the connect time is logged from it
static int net_ids[64], net_dis[64], n_nets;
static int select_pending;	// a restart while wpa_supplicant was starting: the network just joined first once it answers
static unsigned long long loaded_hash;	// wifi.conf's bytes as last loaded: a reload of the same file changes nothing

// ---- clients ----------------------------------------------------------------------------------------------------
enum { C_NONE, C_READY, C_SCAN_READY, C_SCANRES, C_STOPPED };
#define MAXC 16
#define CLIENT_MS 2000	// how long a client waits to connect, and then for each part of the answer
#define KA_MS 1000	// a "." to a client kept waiting (on the radio), well within its 2 s
static struct client { int fd, wait, len; long long deadline, ka; char buf[512]; } cl[MAXC];

// a client kept until wpa_supplicant has done something (or ms pass), told "." every second meanwhile
static void hold(struct client *c, int wait, int ms)
{
	c->wait = wait;
	c->deadline = now + ms;
	c->ka = now + KA_MS;
}

static void reply(struct client *c, int code, const char *text)
{
	char h[16];
	int fl = fcntl(c->fd, F_GETFL);
	fcntl(c->fd, F_SETFL, fl & ~O_NONBLOCK);
	struct timeval tv = { 1, 0 };	// (one that stopped reading doesn't stop the daemon)
	setsockopt(c->fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
	snprintf(h, sizeof h, "%d\n", code);
	struct { const char *p; size_t n; } parts[2] = { { h, strlen(h) }, { text ? text : "", text ? strlen(text) : 0 } };
	for (int i = 0; i < 2; i++)
		for (size_t off = 0; off < parts[i].n;)
		{
			ssize_t k = send(c->fd, parts[i].p + off, parts[i].n - off, MSG_NOSIGNAL);
			if (k <= 0) { if (k < 0 && errno == EINTR) continue; i = 2; break; }
			off += k;
		}
	close(c->fd);
	c->fd = -1;
	c->wait = C_NONE;
	c->len = 0;
}

static void reply_waiting(int wait, int code, const char *text)
{
	for (int i = 0; i < MAXC; i++)
		if (cl[i].fd >= 0 && cl[i].wait == wait) reply(&cl[i], code, text);
}

static int waiting(int wait)
{
	for (int i = 0; i < MAXC; i++)
		if (cl[i].fd >= 0 && cl[i].wait == wait) return 1;
	return 0;
}

// ---- wpa_supplicant's control socket ----------------------------------------------------------------------------
static char rbuf[16384];

static int unix_dgram(const char *local, const char *remote)
{
	int s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (s < 0) return -1;
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	unlink(local);
	snprintf(a.sun_path, sizeof a.sun_path, "%s", local);
	if (bind(s, (struct sockaddr *)&a, sizeof a) < 0) goto bad;
	snprintf(a.sun_path, sizeof a.sun_path, "%s", remote);
	if (connect(s, (struct sockaddr *)&a, sizeof a) < 0) goto bad;
	return s;
bad:
	close(s);
	unlink(local);
	return -1;
}

// a request and its reply (wpa_supplicant answers in microseconds; 3 s is a hung one). The request socket isn't
// ATTACHed, so nothing but replies comes on it; a late reply to one that timed out is dropped before the next.
// xfer_sendfail: the request couldn't even be sent (the socket at the other end gone: wpa_supplicant re-created
// it), as opposed to no answer.
static int xfer_sendfail;
static const char *xfer(int fd, const char *cmd, int ms)
{
	char junk[64];
	xfer_sendfail = 0;
	if (fd < 0) return NULL;
	while (recv(fd, junk, sizeof junk, MSG_DONTWAIT) >= 0) {}
	if (send(fd, cmd, strlen(cmd), MSG_DONTWAIT) < 0) { xfer_sendfail = errno != EINTR; return NULL; }
	long long end = now_ms() + ms;
	for (;;)
	{
		long long left = end - now_ms();
		struct pollfd p = { fd, POLLIN, 0 };
		if (left <= 0) return NULL;
		int r = poll(&p, 1, (int)left);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) return NULL;
		ssize_t k = recv(fd, rbuf, sizeof rbuf - 1, 0);
		if (k < 0) { if (errno == EINTR) continue; return NULL; }
		rbuf[k] = 0;
		if (fd == ev_fd && rbuf[0] == '<') continue;	// (ATTACH's reply: an event can't come before it, but still)
		return rbuf;
	}
}

static int wpa_reopen(const char *why);

static const char *wpa(const char *fmt, ...)
{
	char cmd[4096];
	va_list a;
	va_start(a, fmt);
	vsnprintf(cmd, sizeof cmd, fmt, a);
	va_end(a);
	// one that didn't answer isn't asked again (load_networks alone sends hundreds: 3 s each, the daemon deaf for
	// minutes); timers() restarts it
	if (wpa_hung) return NULL;
	const char *r = xfer(rq_fd, cmd, 3000);
	// a send that fails: the socket is gone (wpa_supplicant re-creates it after an event it couldn't deliver, and
	// ours stay connected to the old one): both opened again, the events re-ATTACHed, the state read again, and the
	// request sent once more. Only one that can't be reached that way is taken as hung.
	if (!r && xfer_sendfail && wst == W_RUNNING && wpa_reopen("gone")) r = xfer(rq_fd, cmd, 3000);
	if (!r && !wpa_hung) lg("wpa_supplicant: no answer to %.*s", (int)strcspn(cmd, " "), cmd);
	if (!r && rq_fd >= 0) wpa_hung = 1;
	return r;
}

static int wpa_ok(const char *r) { return r && !strncmp(r, "OK", 2); }

static void wpa_close(void)
{
	if (rq_fd >= 0) close(rq_fd);
	if (ev_fd >= 0) close(ev_fd);
	rq_fd = ev_fd = -1;
	wpa_hung = 0;
	unlink(P_rq);
	unlink(P_ev);
}

static int wpa_open(void)
{
	rq_fd = unix_dgram(P_rq, P_ctrl);
	ev_fd = rq_fd < 0 ? -1 : unix_dgram(P_ev, P_ctrl);
	const char *r;
	if (ev_fd < 0 || !(r = xfer(rq_fd, "PING", 1000)) || strncmp(r, "PONG", 4) || !wpa_ok(xfer(ev_fd, "ATTACH", 1000)))
	{
		wpa_close();
		return 0;
	}
	return 1;
}

// what a STATUS reply says: 1 connected (COMPLETED; *ssid set), 0 not associated and not on its way (DISCONNECTED,
// INACTIVE, SCANNING, INTERFACE_DISABLED), -1 on its way (authenticating, associating, a handshake: a roam too)
static int status_state(const char *s, char *ssid, size_t n)
{
	const char *p = strstr(s, "\nssid=");
	if (!strncmp(s, "ssid=", 5)) p = s - 1;
	ssid[0] = 0;
	if (p) snprintf(ssid, n, "%.*s", (int)strcspn(p + 6, "\n"), p + 6);
	const char *w = strstr(s, "wpa_state=");
	if (!w) return -1;
	w += 10;
	int l = (int)strcspn(w, "\n");
	if (l == 9 && !strncmp(w, "COMPLETED", 9)) return 1;
	static const char *off[] = { "DISCONNECTED", "INACTIVE", "SCANNING", "INTERFACE_DISABLED" };
	for (unsigned i = 0; i < sizeof off / sizeof *off; i++)
		if ((int)strlen(off[i]) == l && !strncmp(w, off[i], l)) return 0;
	return -1;
}

static void on_connected(void);
static void on_disconnected(const char *what);
static int ev_read(void);

// after events may have been missed (a monitor re-ATTACHed, the sockets opened again): the state from STATUS, with
// what a CONNECTED or DISCONNECTED event would have done
static void resync(const char *why)
{
	char ssid[sizeof cur_ssid];
	const char *s = wpa("STATUS");
	if (!s) return;
	int st = status_state(s, ssid, sizeof ssid);
	if (st == 1 && (!connected || strcmp(ssid, cur_ssid))) { lg("events missed (%s): connected after all", why); on_connected(); }
	else if (st == 0 && connected) on_disconnected(why);
}

// both sockets anew (wpa_supplicant re-created its own: after an event it couldn't deliver to some monitor, or a
// new wpa_supplicant on the same path), the events ATTACHed again and the state read again. 0: not reachable (hung).
static int reopening;
static int wpa_reopen(const char *why)
{
	if (reopening) return 0;
	wpa_close();
	if (!wpa_open())
	{
		lg("wpa_supplicant's control socket %s and not answering", why);
		wpa_hung = 1;
		return 0;
	}
	lg("wpa_supplicant's control socket %s: opened again", why);
	reopening = 1;
	resync(why);
	reopening = 0;
	return !wpa_hung;
}

// the event monitor ATTACHed again (wpa_supplicant detaches one it failed to deliver to more than 10 times; ATTACH
// on an attached one changes nothing), then the state read again
static void wpa_monitor(const char *why)
{
	if (wst != W_RUNNING || wpa_hung) return;
	if (ev_read() && wpa_ok(xfer(ev_fd, "ATTACH", 1000))) resync(why);	// (what had come read first: xfer drops it)
	else if (ev_fd >= 0 && !xfer_sendfail) { lg("wpa_supplicant: no answer to ATTACH"); wpa_hung = 1; }
	else wpa_reopen(why);
}

// ---- banana/wifi.conf to wpa_supplicant -------------------------------------------------------------------------
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

// an ssid= value as wpa_supplicant's config reads it (wpa_config_parse_string): "raw bytes up to the last quote",
// P"printf-escaped" or hex, the closing quote ending the value; the bytes, 1 to 32 of them (-1: none it would take)
static int ssid_decode(const char *v, unsigned char *out)
{
	int n = 0;
	if (v[0] == '"')
	{
		const char *e = strrchr(v + 1, '"');
		if (!e || e[1]) return -1;
		for (const char *p = v + 1; p < e; p++) { if (n == 32) return -1; out[n++] = (unsigned char)*p; }
	}
	else if (v[0] == 'P' && v[1] == '"')
	{
		const char *e = strrchr(v + 2, '"');
		if (!e || e[1]) return -1;
		// as printf_decode(): \\ \" \n \r \t \e, \x with two hex digits (or one), \ooo up to three octal digits
		// (wrapping at 256); any other escape loses its backslash (the character read as itself), and so does
		// "\x" with no digit; a backslash at the very end goes
		for (const char *p = v + 2; p < e;)
		{
			int c = (unsigned char)*p++;
			if (c == '\\')
			{
				if (p == e) break;
				switch (*p)
				{
				case '\\': case '"': c = *p++; break;
				case 'n': c = '\n'; p++; break;
				case 'r': c = '\r'; p++; break;
				case 't': c = '\t'; p++; break;
				case 'e': c = 033; p++; break;
				case 'x':
					if (++p == e || hexv(*p) < 0) continue;
					c = hexv(*p++);
					if (p < e && hexv(*p) >= 0) c = c * 16 + hexv(*p++);
					break;
				case '0': case '1': case '2': case '3': case '4': case '5': case '6': case '7':
					c = *p++ - '0';
					for (int k = 0; k < 2 && p < e && *p >= '0' && *p <= '7'; k++) c = c * 8 + (*p++ - '0');
					c &= 0xff;
					break;
				default: continue;
				}
			}
			if (n == 32) return -1;
			out[n++] = (unsigned char)c;
		}
	}
	else
	{
		size_t l = strlen(v);
		if (!l || l % 2 || l > 64) return -1;
		for (size_t i = 0; i < l; i += 2)
		{
			if (hexv(v[i]) < 0 || hexv(v[i + 1]) < 0) return -1;
			out[n++] = (unsigned char)(hexv(v[i]) * 16 + hexv(v[i + 1]));
		}
	}
	return n ? n : -1;
}

// priority= as the daemon ranks networks and as it sends it: wpa_supplicant reads strtol(v, 0) into an int (decimal,
// 0x hex, 0 octal, nothing after it) and wraps what doesn't fit. Settings writes "the top + 1", and SETX-10's
// overflow turned that into -2147483648, the lowest; a hand-written 2147483647 means "first" too. So anything past
// +-PRIO_MAX counts as PRIO_MAX, both ways, and among equals the block earlier in the file wins (where Settings puts
// the network it joins or prefers). 0: not a number (wpa_supplicant would refuse it: priority 0).
#define PRIO_MAX 1000000
static int prio_parse(const char *v, int *out)
{
	char *end;
	errno = 0;
	long long x = strtoll(v, &end, 0);
	if (*end) return 0;
	*out = errno == ERANGE || x > PRIO_MAX || x < -PRIO_MAX ? PRIO_MAX : (int)x;
	return 1;
}

// a line of wifi.conf; the rest of one longer than the buffer is skipped (not read as a line of its own, where a
// key=value in a long comment's tail would have been taken)
static char *conf_line(char *buf, int n, FILE *f, int quiet)
{
	if (!fgets(buf, n, f)) return NULL;
	size_t l = strlen(buf);
	if (l == (size_t)n - 1 && buf[l - 1] != '\n')
	{
		int ch;
		while ((ch = getc(f)) != EOF && ch != '\n') {}
		if (!quiet) lg("wifi.conf: a line over %d bytes skipped", n - 2);
		buf[0] = 0;
	}
	return buf;
}

// the file's bytes (FNV-1a), to see whether a reload changes anything
static unsigned long long conf_hash(void)
{
	unsigned long long h = 14695981039346656037ULL;
	FILE *f = fopen(CONF, "re");
	if (!f) return 1;
	int ch;
	while ((ch = getc(f)) != EOF) h = (h ^ (unsigned char)ch) * 1099511628211ULL;
	fclose(f);
	return h;
}

// a config line without its comment and the spaces around it, as wpa_supplicant reads one: a # after the last
// quote (or anywhere, with no quote) starts the comment; one before it is part of the value ("a#b", "say "hi"#x")
static char *clean(char *s)
{
	char *q = strchr(s, '"');
	if (q) q = strrchr(q + 1, '"');
	char *h = strchr(q ? q : s, '#');
	if (h) *h = 0;
	while (isspace((unsigned char)*s)) s++;
	size_t l = strlen(s);
	while (l && isspace((unsigned char)s[l - 1])) s[--l] = 0;
	return s;
}

// wpa_supplicant's own file: the control socket, scans that back off from 3 s to 5 min while no known network is in
// reach (the radio mostly asleep), and wifi.conf's global lines (country=...); the networks come over the socket
static void write_wpa_conf(void)
{
	FILE *o = fopen(P_wpaconf, "we"), *f = fopen(CONF, "re");
	if (!o) { if (f) fclose(f); return; }
	fprintf(o, "ctrl_interface=%s\nupdate_config=0\nautoscan=exponential:3:300\n", CTRL);
	char line[1024];
	int in = 0;
	while (f && conf_line(line, sizeof line, f, 1))
	{
		char *t = clean(line);
		if (!*t) continue;
		if (!in && !strcmp(t, "network={")) { in = 1; continue; }
		if (in) { if (!strcmp(t, "}")) in = 0; continue; }
		if (strncmp(t, "ctrl_interface", 14) && strncmp(t, "update_config", 13) && strncmp(t, "autoscan", 8)) fprintf(o, "%s\n", t);
	}
	if (f) fclose(f);
	fclose(o);
}

static void enable_all(void)
{
	for (int i = 0; i < n_nets; i++)
		if (!net_dis[i]) wpa("ENABLE_NETWORK %d", net_ids[i]);
	select_id = -1;
}

// every network block, key by key, the SSID always as hex (any bytes, quotes, UTF-8, control characters). select_top:
// the highest priority one alone at first (Settings has just put the network it joins there), the others back when
// it connects, fails or 25 s pass.
static void load_networks(int select_top)
{
	loaded_hash = conf_hash();
	wpa("REMOVE_NETWORK all");
	n_nets = 0;
	select_id = -1;
	FILE *f = fopen(CONF, "re");
	if (!f) return;
	char line[1024];
	int id = -1, in = 0, prio = 0, dis = 0, top = -1, topprio = INT_MIN;
	while (conf_line(line, sizeof line, f, 0))
	{
		char *t = clean(line);
		if (!*t) continue;
		if (!in)
		{
			if (strcmp(t, "network={")) continue;
			const char *r = wpa("ADD_NETWORK");
			in = 1;
			id = r && isdigit((unsigned char)r[0]) ? atoi(r) : -1;
			prio = dis = 0;
			continue;
		}
		if (!strcmp(t, "}"))
		{
			in = 0;
			if (id < 0 || n_nets == 64) continue;
			net_ids[n_nets] = id;
			net_dis[n_nets++] = dis;
			if (!dis && prio > topprio) { topprio = prio; top = id; }	// (strictly: the first of equals)
			continue;
		}
		char *eq = strchr(t, '=');
		if (id < 0 || !eq) continue;
		*eq = 0;
		char *k = clean(t), *v = clean(eq + 1);
		const char *r;
		if (!strcmp(k, "ssid"))
		{
			unsigned char b[32];
			char hex[65];
			int n = ssid_decode(v, b);
			if (n < 0) { lg("wifi.conf: an ssid wpa_supplicant wouldn't take: %s", v); continue; }
			for (int i = 0; i < n; i++) snprintf(hex + 2 * i, 3, "%02x", b[i]);
			r = wpa("SET_NETWORK %d ssid %s", id, hex);
		}
		else if (!strcmp(k, "priority"))
		{
			int p;
			if (!prio_parse(v, &p)) { lg("wifi.conf: network %d: priority %s isn't a number: 0", id, v); continue; }
			prio = p;
			r = wpa("SET_NETWORK %d priority %d", id, p);	// (the number ranked by: wpa_supplicant's order the same)
		}
		else
		{
			if (!strcmp(k, "disabled")) dis = atoi(v) == 1;
			r = wpa("SET_NETWORK %d %s %s", id, k, v);
		}
		if (!wpa_ok(r)) lg("wifi.conf: network %d: %s not taken", id, k);	// (never the value: a password)
	}
	fclose(f);
	if (select_top && top >= 0)
	{
		if (wpa_ok(wpa("SELECT_NETWORK %d", top))) { select_id = top; select_deadline = now + 25000; }
		else enable_all();
	}
	else enable_all();
}

// ---- events -----------------------------------------------------------------------------------------------------
static void run_online(void)
{
	online_done = 1;
	char *argv[] = { "sh", "-c", (char *)ONLINE, NULL };
	spawn("/bin/sh", argv);
}

static void dhcp_stop(void)
{
	if (dhcp_pid > 0) kill(dhcp_pid, SIGTERM);	// (reaped as any child; the script's deconfig takes the address)
	if (dhcp_pid > 0) unlink(P_dhcppid);
	dhcp_pid = 0;
	dhcp_grace = 0;
	online_done = 0;
	// BusyBox udhcpc runs no deconfig on SIGTERM (only with -R), so no RTM_DELADDR comes and the old address stays on
	// wlan0 until the next udhcpc's deconfig: not ours any more all the same, or the online hook would run before the
	// next lease is bound
	have_ip = 0;
}

static void dhcp_start(void)
{
	pid_t old = read_pid(P_dhcppid);	// one the script started
	if (old > 0 && old != dhcp_pid) kill(old, SIGTERM);
	char *argv[] = { "udhcpc", "-f", "-t", "5", "-A", "10", "-i", (char *)IFACE, "-p", P_dhcppid, "-s", (char *)DHCP_SCRIPT, NULL };
	dhcp_pid = spawn(DHCP, argv);
	if (dhcp_pid > 0) write_pid(P_dhcppid, dhcp_pid);
	else dhcp_pid = 0;
	dhcp_grace = 0;
}

static void scan_finish(void)
{
	scan_pending = 0;
	const char *r = wst == W_RUNNING ? wpa("SCAN_RESULTS") : NULL;
	reply_waiting(C_SCANRES, r ? 0 : 1, r ? r : "");
}

static void scan_start(void)
{
	if (scan_pending) return;
	const char *r = wpa("SCAN");
	// FAIL-BUSY: one is running already (wpa_supplicant's own first scan, or autoscan's): its results come all the same
	if (r && (wpa_ok(r) || !strncmp(r, "FAIL-BUSY", 9))) { scan_pending = 1; scan_deadline = now + 10000; }
	else scan_finish();
}

// the text after "key=" up to a space (or, for ssid="...", the escaped name between the quotes)
static void field(const char *ev, const char *key, char *out, size_t n)
{
	char k[40];
	snprintf(k, sizeof k, " %s=", key);
	const char *p = strstr(ev, k);
	out[0] = 0;
	if (!p) return;
	p += strlen(k);
	size_t i = 0;
	if (*p == '"')
	{
		for (p++; *p && *p != '"' && i + 2 < n; p++)
		{
			if (*p == '\\' && p[1]) out[i++] = *p++;
			out[i++] = *p;
		}
	}
	else
		while (*p && *p != ' ' && *p != ']' && i + 1 < n) out[i++] = *p++;
	out[i] = 0;
}

static void on_connected(void)
{
	connected = 1;
	err[0] = err_ssid[0] = 0;
	wpa_fails = 0;
	recon_step = 0;
	recon_at = 0;
	char prev[sizeof cur_ssid];
	snprintf(prev, sizeof prev, "%s", cur_ssid);	// (kept across a disconnect or a sleep: the network the lease is from)
	cur_ssid[0] = 0;
	const char *s = wpa("STATUS");
	if (s) status_state(s, cur_ssid, sizeof cur_ssid);
	if (t_mark) { lg("connected to %s, %lld ms after %s came", cur_ssid, now - t_mark, IFACE); t_mark = 0; }
	else lg("connected to %s", cur_ssid);
	if (select_id >= 0) enable_all();
	// still holding an address (a short drop, or a sleep without unloading the module): renewed, not asked again
	// only on the same network: another one (restart after Settings joined one, a drop and a switch) would get a
	// unicast renew to the old server and then rebinds for the old address, seconds before a DISCOVER
	if (dhcp_pid > 0 && strcmp(prev, cur_ssid)) { lg("another network: address asked again"); dhcp_stop(); }
	if (dhcp_pid > 0) { kill(dhcp_pid, SIGUSR1); dhcp_grace = 0; }
	else dhcp_start();
	if (have_ip && !online_done) run_online();
}

static void on_disconnected(const char *what)
{
	if (!connected) return;
	connected = 0;
	lg("disconnected (%s)", what);
	if (!asleep && dhcp_pid > 0) dhcp_grace = now + GRACE_MS;	// back within it: the same address, renewed
	if (!asleep && n_nets) { recon_step = 0; recon_at = now + RECON_MS; }
}

static void on_event(char *ev)
{
	ev[strcspn(ev, "\n")] = 0;
	if (ev[0] == '<') { char *e = strchr(ev, '>'); if (e) ev = e + 1; }
	if (!strncmp(ev, "CTRL-EVENT-CONNECTED", 20)) on_connected();
	else if (!strncmp(ev, "CTRL-EVENT-DISCONNECTED", 23)) on_disconnected(ev[23] ? ev + 24 : "");
	else if (!strncmp(ev, "CTRL-EVENT-SSID-TEMP-DISABLED", 29))
	{
		char reason[32], id[16];
		field(ev, "reason", reason, sizeof reason);
		field(ev, "ssid", err_ssid, sizeof err_ssid);
		field(ev, "id", id, sizeof id);
		for (char *p = reason; *p; p++) *p = tolower((unsigned char)*p);
		snprintf(err, sizeof err, "%s", reason[0] ? reason : "failed");
		lg("%s: %s", err_ssid, err);
		if (select_id >= 0 && atoi(id) == select_id) enable_all();	// the one just joined fails: the others again
	}
	else if (!strncmp(ev, "CTRL-EVENT-SCAN-RESULTS", 23) || !strncmp(ev, "CTRL-EVENT-SCAN-FAILED", 22))
	{
		if (scan_pending) scan_finish();
	}
}

// every event waiting; 0: no event socket (any more)
static int ev_read(void)
{
	char b[4096];
	while (ev_fd >= 0)
	{
		ssize_t k = recv(ev_fd, b, sizeof b - 1, MSG_DONTWAIT);
		if (k <= 0) break;
		b[k] = 0;
		on_event(b);
	}
	return ev_fd >= 0;
}

// ---- wpa_supplicant, the process --------------------------------------------------------------------------------
static void wpa_start(void)
{
	// one still answering on the socket (left by the script, or a daemon before this one): asked to go first
	int s = unix_dgram(P_rq, P_ctrl);
	if (s >= 0)
	{
		const char *r = xfer(s, "PING", 500);
		if (r && !strncmp(r, "PONG", 4))
		{
			lg("a wpa_supplicant already on %s: stopping it", IFACE);
			xfer(s, "TERMINATE", 500);
			for (int i = 0; i < 20 && access(P_ctrl, F_OK) == 0; i++) usleep(50000);
		}
		close(s);
		unlink(P_rq);
	}
	unlink(P_ctrl);
	write_wpa_conf();
	if_updown(1);
	char *argv[] = { "wpa_supplicant", "-i", (char *)IFACE, "-c", P_wpaconf, NULL };
	wpa_pid = spawn(WPA, argv);
	if (wpa_pid <= 0) { wpa_pid = 0; wpa_retry_at = now + 5000; return; }
	write_pid(P_wpapid, wpa_pid);
	wst = W_STARTING;
	wpa_deadline = now + 10000;
	probe_at = now + 20;
	lg("wpa_supplicant started on %s", IFACE);
}

static int in_fd = -1;	// inotify on wpa_supplicant's socket directory: its socket re-created

static void wpa_ready(void)
{
	wst = W_RUNNING;
	// (a socket created there under the same name from now on: wpa_supplicant re-created it, the daemon's sockets
	// left connected to the old one, its events going nowhere)
	if (in_fd >= 0)
	{
		char junk[1024] __attribute__((aligned(__alignof__(struct inotify_event))));
		if (inotify_add_watch(in_fd, CTRL, IN_CREATE | IN_MOVED_TO) < 0) lg("inotify %s: %s", CTRL, strerror(errno));
		while (read(in_fd, junk, sizeof junk) > 0) {}	// (this one's own start: the sockets just opened are on it)
	}
	load_networks(select_pending);
	select_pending = 0;
	if (asleep) wpa("DISCONNECT");	// (started again while asleep, after a hang: no connecting before the wake)
	reply_waiting(C_READY, 0, "OK\n");
	if (waiting(C_SCAN_READY))
	{
		for (int i = 0; i < MAXC; i++)
			if (cl[i].fd >= 0 && cl[i].wait == C_SCAN_READY) hold(&cl[i], C_SCANRES, 12000);
		scan_start();
	}
}

static void wpa_stop(void)
{
	dhcp_stop();
	if ((wst != W_RUNNING || !wpa_ok(wpa("TERMINATE"))) && wpa_pid > 0) kill(wpa_pid, SIGTERM);	// (one not answering too)
	wpa_close();
	connected = 0;
	wst = W_STOPPING;
	wpa_deadline = now + 2000;
}

// the next start after 1, 2, 4 ... 60 s (reset on connect or an explicit up)
static int wpa_backoff(void)
{
	int d = 1000 << (wpa_fails < 6 ? wpa_fails : 6);
	if (d > 60000) d = 60000;
	wpa_fails++;
	wpa_retry_at = now + d;
	return d;
}

static void wpa_exited(int status)
{
	int was = wst;
	wpa_pid = 0;
	wpa_close();
	unlink(P_wpapid);
	unlink(P_ctrl);
	wst = W_STOPPED;
	connected = 0;
	select_id = -1;
	if (scan_pending) scan_finish();
	dhcp_stop();
	if (was != W_STOPPING && desired && link_present)
	{
		int d = wpa_backoff();
		lg("wpa_supplicant left (status %d): again in %d s", WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status), d / 1000);
	}
	if (!desired) if_updown(0);
}

static void reap(void)
{
	int st;
	pid_t p;
	while ((p = waitpid(-1, &st, WNOHANG)) > 0)
	{
		if (p == wpa_pid) wpa_exited(st);
		else if (p == dhcp_pid)
		{
			dhcp_pid = 0;
			unlink(P_dhcppid);
			if (wst == W_RUNNING && connected)
			{
				int d = 1000 << (dhcp_fails < 6 ? dhcp_fails : 6);
				dhcp_fails++;
				dhcp_retry_at = now + (d > 60000 ? 60000 : d);
				lg("udhcpc left: again in %d s", d / 1000);
			}
		}
	}
}

// ---- netlink: wlan0 coming and going, its address -------------------------------------------------------------
static int nl_fd = -1;

static int nl_open(void)
{
	if (FAKE_NL)
	{
		int s = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
		struct sockaddr_un a = { .sun_family = AF_UNIX };
		snprintf(a.sun_path, sizeof a.sun_path, "%s", FAKE_NL);
		unlink(FAKE_NL);
		if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) < 0) return -1;
		return s;
	}
	int s = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_ROUTE);
	struct sockaddr_nl a = { .nl_family = AF_NETLINK, .nl_groups = RTMGRP_LINK | RTMGRP_IPV4_IFADDR };
	if (s >= 0 && NL_RCVBUF > 0) setsockopt(s, SOL_SOCKET, SO_RCVBUF, &NL_RCVBUF, sizeof NL_RCVBUF);
	if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) < 0) return -1;
	return s;
}

static void link_check(void)
{
	int was = link_present;
	link_present = access(P_link, F_OK) == 0;
	if (link_present && !ifindex && !FAKE_NL) ifindex = if_nametoindex(IFACE);
	if (link_present && !was) t_mark = now;
}

// what a link and address dump found for IFACE
struct nlseen { int link, index, addr; };

// one rtnetlink message: acted on (d NULL), or noted as part of a dump
static void nl_msg(struct nlmsghdr *h, struct nlseen *d)
{
	if ((h->nlmsg_type == RTM_NEWLINK || h->nlmsg_type == RTM_DELLINK) && h->nlmsg_len >= NLMSG_LENGTH(sizeof(struct ifinfomsg)))
	{
		struct ifinfomsg *i = NLMSG_DATA(h);
		int al = IFLA_PAYLOAD(h);
		char name[IFNAMSIZ] = "";
		for (struct rtattr *a = IFLA_RTA(i); RTA_OK(a, al); a = RTA_NEXT(a, al))
			if (a->rta_type == IFLA_IFNAME) snprintf(name, sizeof name, "%.*s", (int)RTA_PAYLOAD(a), (char *)RTA_DATA(a));
		int add = h->nlmsg_type == RTM_NEWLINK;
		if (d) { if (add && !strcmp(name, IFACE)) { d->link = 1; d->index = i->ifi_index; } return; }
		if (!strcmp(name, IFACE))
		{
			if (add && !link_present) { t_mark = now; lg("%s appeared", IFACE); }
			if (!add && link_present) lg("%s went", IFACE);
			link_present = add;
			ifindex = i->ifi_index;
		}
		else if (ifindex && i->ifi_index == ifindex && name[0]) link_present = 0;	// renamed away
	}
	else if ((h->nlmsg_type == RTM_NEWADDR || h->nlmsg_type == RTM_DELADDR) && h->nlmsg_len >= NLMSG_LENGTH(sizeof(struct ifaddrmsg)))
	{
		struct ifaddrmsg *a = NLMSG_DATA(h);
		int al = IFA_PAYLOAD(h);
		char label[IFNAMSIZ] = "";
		if (a->ifa_family != AF_INET) return;
		for (struct rtattr *r = IFA_RTA(a); RTA_OK(r, al); r = RTA_NEXT(r, al))
			if (r->rta_type == IFA_LABEL) snprintf(label, sizeof label, "%.*s", (int)RTA_PAYLOAD(r), (char *)RTA_DATA(r));
		int idx = d ? d->index : ifindex;
		if (strcmp(label, IFACE) && (!idx || (int)a->ifa_index != idx)) return;
		if (d) { if (h->nlmsg_type == RTM_NEWADDR) d->addr = 1; return; }
		have_ip = h->nlmsg_type == RTM_NEWADDR;
		if (have_ip)
		{
			dhcp_fails = 0;
			if (connected && !online_done) run_online();
		}
	}
}

static char nlbuf[32768] __attribute__((aligned(4)));	// (aligned for nlmsghdr; a link message can pass 8 KB)

// a dump of every link (RTM_GETLINK) or IPv4 address (RTM_GETADDR), on a socket of its own: 1 done, 0 failed, -1
// interrupted (NLM_F_DUMP_INTR: things changed under the kernel's walk, to be asked again)
static int nl_dump(int s, int type, struct nlseen *d)
{
	static unsigned seq;
	struct { struct nlmsghdr h; union { struct ifinfomsg i; struct ifaddrmsg a; } u; } rq;
	memset(&rq, 0, sizeof rq);
	rq.h.nlmsg_len = NLMSG_LENGTH(type == RTM_GETLINK ? sizeof rq.u.i : sizeof rq.u.a);
	rq.h.nlmsg_type = type;
	rq.h.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
	rq.h.nlmsg_seq = ++seq;
	if (type == RTM_GETADDR) rq.u.a.ifa_family = AF_INET;
	struct sockaddr_nl k = { .nl_family = AF_NETLINK };
	if (sendto(s, &rq, rq.h.nlmsg_len, 0, (struct sockaddr *)&k, sizeof k) < 0) return 0;
	int intr = 0;
	long long end = now_ms() + 2000;
	for (;;)
	{
		struct pollfd p = { s, POLLIN, 0 };
		long long left = end - now_ms();
		if (left <= 0) return 0;
		int r = poll(&p, 1, (int)left);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) return 0;
		struct sockaddr_nl from = { 0 };
		socklen_t fl = sizeof from;
		ssize_t n = recvfrom(s, nlbuf, sizeof nlbuf, MSG_DONTWAIT, (struct sockaddr *)&from, &fl);
		if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
		if (n <= 0) return 0;
		if (from.nl_pid != 0) continue;
		int len = (int)n;
		for (struct nlmsghdr *h = (struct nlmsghdr *)nlbuf; NLMSG_OK(h, len); h = NLMSG_NEXT(h, len))
		{
			if (h->nlmsg_seq != seq) continue;
			if (h->nlmsg_flags & NLM_F_DUMP_INTR) intr = 1;
			if (h->nlmsg_type == NLMSG_DONE) return intr ? -1 : 1;
			if (h->nlmsg_type == NLMSG_ERROR) return 0;
			nl_msg(h, d);
		}
	}
}

// messages were lost (ENOBUFS: a burst the socket's buffer couldn't hold): wlan0's presence, index and address read
// again from the kernel, and acted on as if each change had been heard
static void nl_resync(void)
{
	struct nlseen d;
	int r = 0;
	if (!FAKE_NL)
	{
		int s = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);
		for (int tries = 0; s >= 0 && tries < 3; tries++)
		{
			memset(&d, 0, sizeof d);
			r = nl_dump(s, RTM_GETLINK, &d);
			if (r > 0) r = nl_dump(s, RTM_GETADDR, &d);
			if (r >= 0) break;
		}
		if (s >= 0) close(s);
	}
	if (r <= 0) { lg("netlink: messages lost: %s from /sys only", IFACE); link_check(); return; }
	int was = link_present;
	link_present = d.link;
	ifindex = d.link ? d.index : 0;
	if (link_present && !was) { t_mark = now; lg("%s appeared", IFACE); }
	if (!link_present && was) lg("%s went", IFACE);
	// an address is ours while our udhcpc runs (one a stopped udhcpc left behind isn't: see dhcp_stop)
	int ip = d.addr && link_present && dhcp_pid > 0;
	lg("netlink: messages lost: read again: %s %s, index %d, address %s", IFACE, link_present ? "present" : "absent", ifindex, ip ? "yes" : "no");
	if (ip && !have_ip)
	{
		have_ip = 1;
		dhcp_fails = 0;
		if (connected && !online_done) run_online();
	}
	else if (!ip) have_ip = 0;
}

static void nl_read(void)
{
	int lost = 0;
	for (;;)
	{
		struct sockaddr_nl from = { 0 };
		socklen_t fl = sizeof from;
		ssize_t k = recvfrom(nl_fd, nlbuf, sizeof nlbuf, MSG_DONTWAIT, (struct sockaddr *)&from, &fl);
		// messages lost: the ones still queued (older) read first, then the whole picture asked for
		if (k < 0 && errno == ENOBUFS) { lost = 1; continue; }
		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) break;
		// the kernel's only (port 0): any local process may unicast to this socket, and a forged RTM_DELLINK would
		// stop Wi-Fi (the fake netlink of the tests is a unix socket)
		if (!FAKE_NL && (fl < sizeof from || from.nl_family != AF_NETLINK || from.nl_pid != 0)) continue;
		int len = (int)k;
		for (struct nlmsghdr *h = (struct nlmsghdr *)nlbuf; NLMSG_OK(h, len); h = NLMSG_NEXT(h, len)) nl_msg(h, NULL);
	}
	if (lost) nl_resync();
}

// ---- the whole picture, after anything happened -----------------------------------------------------------------
static char state_text[1024];

static void state(char *o, size_t n)
{
	snprintf(o, n, "desired=%s\ninterface=%s\nsupplicant=%s\nconnection=%s\nssid=%s\naddress=%s\nasleep=%s\nerror=%s\nerror_ssid=%s\n",
		desired ? "on" : "off", link_present ? "present" : "absent", wnames[wst], connected ? "connected" : "disconnected",
		connected ? cur_ssid : "", have_ip ? "yes" : "no", asleep ? (sleep_unload ? "unload" : "yes") : "no", err, err_ssid);
}

static void reconcile(void)
{
	int want = desired && link_present && !(asleep && sleep_unload);
	if (want && wst == W_STOPPED && now >= wpa_retry_at) wpa_start();
	if (!want && (wst == W_STARTING || wst == W_RUNNING)) wpa_stop();
	if (wst != W_RUNNING) { if (dhcp_pid) dhcp_stop(); }
	else if (connected && !dhcp_pid && now >= dhcp_retry_at) dhcp_start();
	else if (!connected && dhcp_pid && dhcp_grace && now >= dhcp_grace) { lg("no network for %d s: address given up", GRACE_MS / 1000); dhcp_stop(); }
	if (wst == W_STOPPED) reply_waiting(C_STOPPED, 0, "");
	char s[1024];
	state(s, sizeof s);
	if (strcmp(s, state_text)) { strcpy(state_text, s); write_file(P_state, s); }
}

static void timers(void)
{
	if (wst == W_STARTING && now >= probe_at)
	{
		if (wpa_open()) wpa_ready();
		else if (now >= wpa_deadline)
		{
			// (with a backoff: wpa_exited gives none to one stopped on purpose, and this one would be started again
			// at once, every 10 s for good)
			lg("wpa_supplicant never answered: again in %d s", wpa_backoff() / 1000);
			kill(wpa_pid, SIGTERM);
			wst = W_STOPPING;
			wpa_deadline = now + 2000;
		}
		else probe_at = now + 50;
	}
	if (wpa_hung && wst == W_RUNNING)
	{
		lg("wpa_supplicant stopped answering: restarted in %d s", wpa_backoff() / 1000);
		dhcp_stop();
		kill(wpa_pid, SIGTERM);
		wpa_close();
		connected = 0;
		select_id = -1;
		wst = W_STOPPING;
		wpa_deadline = now + 2000;
		if (scan_pending) scan_finish();
	}
	if (wst == W_STOPPING && wpa_pid > 0 && now >= wpa_deadline) { kill(wpa_pid, SIGKILL); wpa_deadline = now + 60000; }
	if (select_id >= 0 && now >= select_deadline) enable_all();
	if (scan_pending && now >= scan_deadline) scan_finish();
	// still not connected: wpa_supplicant normally keeps trying by itself (autoscan); one that has stopped
	// (DISCONNECTED or INACTIVE: a deauth it took as final, every network disabled) is asked again, 5 s, 10, 20 ... 5 min
	if (recon_at && now >= recon_at)
	{
		recon_at = 0;
		if (wst == W_RUNNING && !connected && !asleep && desired)
		{
			const char *s = wpa("STATUS");
			if (s && (strstr(s, "wpa_state=DISCONNECTED") || strstr(s, "wpa_state=INACTIVE")))
			{
				lg("not trying by itself: reconnect");
				wpa("RECONNECT");
			}
			long long d = (long long)RECON_MS << (recon_step < 6 ? ++recon_step : 6);
			recon_at = now + (d > 300000 ? 300000 : d);
		}
	}
	for (int i = 0; i < MAXC; i++)
	{
		struct client *c = &cl[i];
		if (c->fd >= 0 && c->wait != C_NONE && now >= c->ka && now < c->deadline)
		{
			// still waiting on the radio: a "." keeps its client from giving up (2 s), skipped by it
			if (send(c->fd, ".", 1, MSG_DONTWAIT | MSG_NOSIGNAL)) {}
			c->ka = now + KA_MS;
		}
		if (c->fd < 0 || now < c->deadline) continue;
		if (c->wait == C_NONE) { close(c->fd); c->fd = -1; c->len = 0; }	// connected, no command line in 5 s
		else if (c->wait == C_SCANRES || c->wait == C_SCAN_READY) reply(c, 1, "");
		else if (c->wait == C_READY) reply(c, 0, "OK (wpa_supplicant still starting)\n");
		else reply(c, 1, "still stopping\n");
	}
}

static int next_timeout(void)
{
	long long t = LLONG_MAX;
#define AT(cond, when) if ((cond) && (when) < t) t = (when)
	AT(wst == W_STARTING, probe_at);
	AT(wst == W_STOPPING && wpa_pid > 0, wpa_deadline);
	AT(select_id >= 0, select_deadline);
	AT(scan_pending, scan_deadline);
	AT(recon_at, recon_at);
	AT(desired && link_present && wst == W_STOPPED && wpa_retry_at > now, wpa_retry_at);
	AT(!connected && dhcp_pid && dhcp_grace, dhcp_grace);	// (reconcile's own condition: anything wider spins)
	AT(connected && !dhcp_pid && dhcp_retry_at > now, dhcp_retry_at);
	for (int i = 0; i < MAXC; i++) { AT(cl[i].fd >= 0, cl[i].deadline); AT(cl[i].fd >= 0 && cl[i].wait != C_NONE, cl[i].ka); }
	if (t == LLONG_MAX) return -1;	// idle: no wakeups at all
	return t <= now ? 0 : (int)(t - now > INT_MAX ? INT_MAX : t - now);
}

// ---- commands ---------------------------------------------------------------------------------------------------
// wifi.conf again, unless it is the same as loaded: wpa_supplicant's networks (and the connection) left as they are
static void reload(void)
{
	if (wst != W_RUNNING) return;
	if (conf_hash() == loaded_hash) { lg("wifi.conf unchanged: networks kept"); return; }
	load_networks(0);
}

static void command(struct client *c, char *line)
{
	char *cmd = strtok(line, " \t\r\n"), *arg = strtok(NULL, " \t\r\n");
	char out[1024];
	if (!cmd) { reply(c, 2, "usage: up|down|restart|reload|scan|status|state|sleep [unload]|wake\n"); return; }
	if (!strcmp(cmd, "ping")) { reply(c, 0, "PONG\n"); return; }
	if (!strcmp(cmd, "up") || !strcmp(cmd, "restart"))
	{
		int restart = cmd[0] == 'r';
		desired = 1;
		wpa_fails = 0;	// asked for: no backoff left from before
		wpa_retry_at = 0;
		if (wst == W_RUNNING)
		{
			reply(c, 0, "OK\n");	// (first: the networks reach wpa_supplicant after, however long it takes)
			if (restart) { load_networks(1); wpa("AUTOSCAN exponential:3:300"); }
			return;
		}
		if (restart) select_pending = 1;	// (once it answers: the network just joined first, as while running)
		link_check();
		reconcile();
		if (!link_present) { snprintf(out, sizeof out, "OK (waiting for %s)\n", IFACE); reply(c, 0, out); return; }
		hold(c, C_READY, 8000);
		return;
	}
	if (!strcmp(cmd, "reload")) { reply(c, 0, "OK\n"); reload(); return; }
	if (!strcmp(cmd, "down"))
	{
		desired = 0;
		recon_at = 0;
		select_pending = 0;
		reconcile();
		if (wst == W_STOPPED) { if_updown(0); reply(c, 0, ""); return; }
		hold(c, C_STOPPED, 6000);
		return;
	}
	if (!strcmp(cmd, "scan"))
	{
		desired = 1;
		if (wst != W_RUNNING) link_check();
		reconcile();
		if (wst == W_RUNNING) { hold(c, C_SCANRES, 12000); scan_start(); }
		else hold(c, C_SCAN_READY, 12000);
		return;
	}
	if (!strcmp(cmd, "status"))
	{
		const char *r = wst == W_RUNNING ? wpa("STATUS") : NULL;
		char ssid[sizeof cur_ssid];
		int st = r ? status_state(r, ssid, sizeof ssid) : -1;
		reply(c, 0, r ? r : "");
		// what wpa_supplicant says against what its events said (any sent before the reply are read first): one
		// that disagrees means the monitor was dropped (Settings asks every 1.5 s on its Network page)
		if (r && ev_read() && ((st == 1 && (!connected || strcmp(ssid, cur_ssid))) || (st == 0 && connected)))
			wpa_monitor("events missed");
		return;
	}
	if (!strcmp(cmd, "state")) { state(out, sizeof out); reply(c, 0, out); return; }
	if (!strcmp(cmd, "sleep"))
	{
		// answered at once: the sleep hook doesn't wait on wpa_supplicant (a hung one held the suspend 40 s); with the
		// module to unload, the hook waits for supplicant=stopped in wifi-state, a few seconds at most
		asleep = 1;
		sleep_unload = arg && !strcmp(arg, "unload");
		recon_at = 0;
		reply(c, 0, "");
		// a clean goodbye to the access point before the radio goes; the address kept for a renew after (unless the
		// module is unloaded: then wpa_supplicant goes too, and comes back when wlan0 does)
		if (wst == W_RUNNING) { wpa("DISCONNECT"); connected = 0; }
		if (sleep_unload) dhcp_stop();
		reconcile();
		return;
	}
	if (!strcmp(cmd, "wake"))
	{
		asleep = sleep_unload = 0;
		online_done = 0;	// the clock and the rest again once connected
		t_mark = now;
		reply(c, 0, "");	// (at once, as sleep)
		if (wst == W_RUNNING && desired)
		{
			wpa_monitor("wake");	// a monitor dropped while asleep picked up again, and the state read again
			wpa("AUTOSCAN exponential:3:300");	// from 3 s again, not where it had backed off to
			wpa("RECONNECT");
			// (only while not connected: a grace left set while connected is never cleared, and next_timeout would
			// spin on it)
			if (dhcp_pid && !connected) dhcp_grace = now + GRACE_MS + 5000;
		}
		link_check();
		reconcile();
		return;
	}
	reply(c, 2, "usage: up|down|restart|reload|scan|status|state|sleep [unload]|wake\n");
}

static void client_read(struct client *c)
{
	ssize_t k = recv(c->fd, c->buf + c->len, sizeof c->buf - 1 - c->len, MSG_DONTWAIT);
	if (k <= 0)
	{
		if (k < 0 && (errno == EAGAIN || errno == EINTR)) return;
		close(c->fd);	// gone (a waiting one too: Settings closed the page)
		c->fd = -1;
		c->wait = C_NONE;
		c->len = 0;
		return;
	}
	if (c->wait != C_NONE) return;	// (nothing more is read from one waiting)
	c->len += k;
	c->buf[c->len] = 0;
	char *nl = strchr(c->buf, '\n');
	if (!nl && c->len < (int)sizeof c->buf - 1) return;
	if (nl) *nl = 0;
	command(c, c->buf);
}

// ---- the daemon -------------------------------------------------------------------------------------------------
static int listen_fd = -1, lock_fd = -1, ready_fd = -1;

// the daemon's lock is a POSIX record lock (not flock): another process can ask whether it is held (F_GETLK)
// without taking it, so "banana-netd alive" never makes a daemon starting at that moment think one runs already
static int lock_held(void)
{
	int fd = open(P_lock, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return 0;
	struct flock l = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
	int held = fcntl(fd, F_GETLK, &l) == 0 && l.l_type != F_UNLCK;
	close(fd);
	return held;
}

// wpa_supplicant's socket directory changed: its socket created again under our name while it runs (it re-creates
// it after failing to send to a monitor; or another wpa_supplicant there): ours are left on the old one
static void in_read(void)
{
	char b[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
	int again = 0;
	for (;;)
	{
		ssize_t k = read(in_fd, b, sizeof b);
		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) break;
		for (char *q = b; q + sizeof(struct inotify_event) <= b + k;)
		{
			struct inotify_event *e = (struct inotify_event *)q;
			if ((e->mask & IN_Q_OVERFLOW) || (e->len && !strcmp(e->name, IFACE))) again = 1;
			q += sizeof *e + e->len;
		}
	}
	if (again && wst == W_RUNNING && !wpa_hung) wpa_reopen("re-created");
}

static void cleanup_exit(int code)
{
	desired = 0;
	dhcp_stop();
	if (wst == W_STARTING || wst == W_RUNNING) wpa_stop();
	for (int i = 0; i < 60 && wpa_pid > 0; i++)
	{
		int st;
		if (waitpid(wpa_pid, &st, WNOHANG) == wpa_pid) { wpa_pid = 0; break; }
		if (i == 40) kill(wpa_pid, SIGKILL);
		usleep(50000);
	}
	unlink(P_wpapid);
	unlink(P_sock);
	unlink(P_pid);
	unlink(P_state);
	if (FAKE_NL) unlink(FAKE_NL);
	if_updown(0);
	exit(code);
}

static int daemon_main(void)
{
	mkdir(RUN, 0755);
	lock_fd = open(P_lock, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
	struct flock l = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
	if (lock_fd < 0 || fcntl(lock_fd, F_SETLK, &l) < 0)
	{
		if (ready_fd >= 0) { if (write(ready_fd, "A", 1)) {} }
		return 0;	// one is running already
	}
	sigset_t m;
	sigemptyset(&m);
	sigaddset(&m, SIGCHLD);
	sigaddset(&m, SIGTERM);
	sigaddset(&m, SIGINT);
	sigaddset(&m, SIGHUP);
	sigprocmask(SIG_BLOCK, &m, &oldmask);
	signal(SIGPIPE, SIG_IGN);
	int sfd = signalfd(-1, &m, SFD_CLOEXEC | SFD_NONBLOCK);
	nl_fd = nl_open();	// before looking at /sys: wlan0 appearing in between is still heard
	if (sfd < 0 || nl_fd < 0) { lg("signalfd/netlink: %s", strerror(errno)); return 1; }
	in_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);	// (none: a re-created socket is found on the next request)
	listen_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	snprintf(a.sun_path, sizeof a.sun_path, "%s", P_sock);
	unlink(P_sock);
	if (listen_fd < 0 || bind(listen_fd, (struct sockaddr *)&a, sizeof a) < 0 || listen(listen_fd, 8) < 0)
	{
		lg("%s: %s", P_sock, strerror(errno));
		return 1;
	}
	chmod(P_sock, 0660);
	write_pid(P_pid, getpid());
	for (int i = 0; i < MAXC; i++) cl[i].fd = -1;
	now = now_ms();
	link_check();
	t_mark = 0;
	reconcile();
	if (ready_fd >= 0) { if (write(ready_fd, "R", 1)) {} close(ready_fd); ready_fd = -1; }
	lg("ready (%s %s)", IFACE, link_present ? "present" : "not there yet");
	for (;;)
	{
		struct pollfd p[5 + MAXC];
		int slot[5 + MAXC], n = 0;
		p[n++] = (struct pollfd){ sfd, POLLIN, 0 };
		p[n++] = (struct pollfd){ nl_fd, POLLIN, 0 };
		p[n++] = (struct pollfd){ listen_fd, POLLIN, 0 };
		int evi = -1, ini = -1;
		if (ev_fd >= 0) { evi = n; p[n++] = (struct pollfd){ ev_fd, POLLIN, 0 }; }
		if (in_fd >= 0) { ini = n; p[n++] = (struct pollfd){ in_fd, POLLIN, 0 }; }
		int c0 = n;
		for (int i = 0; i < MAXC; i++)
			if (cl[i].fd >= 0) { slot[n] = i; p[n++] = (struct pollfd){ cl[i].fd, POLLIN, 0 }; }
		now = now_ms();
		int r = poll(p, n, next_timeout());
		now = now_ms();
		if (r < 0 && errno != EINTR) { lg("poll: %s", strerror(errno)); return 1; }
		if (r > 0 && p[0].revents)
		{
			struct signalfd_siginfo si;
			while (read(sfd, &si, sizeof si) == sizeof si)
			{
				if (si.ssi_signo == SIGCHLD) reap();
				else if (si.ssi_signo == SIGHUP) reload();
				else { lg("leaving"); cleanup_exit(0); }
			}
		}
		if (r > 0 && p[1].revents) nl_read();
		if (r > 0 && evi >= 0 && p[evi].revents && ev_fd >= 0) ev_read();
		if (r > 0 && ini >= 0 && p[ini].revents) in_read();
		if (r > 0)
			for (int j = c0; j < n; j++)
				if (p[j].revents && cl[slot[j]].fd == p[j].fd) client_read(&cl[slot[j]]);
		if (r > 0 && p[2].revents)
		{
			int fd;
			while ((fd = accept4(listen_fd, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK)) >= 0)
			{
				int i = 0;
				while (i < MAXC && cl[i].fd >= 0) i++;
				if (i == MAXC) { close(fd); continue; }
				// (a command line within 5 s, or the slot is freed: 16 connections that never send one would
				// otherwise lock every client out, the sleep hook's ping too)
				cl[i] = (struct client){ .fd = fd, .deadline = now + 5000 };
			}
		}
		timers();
		reconcile();
	}
}

// ---- the client -------------------------------------------------------------------------------------------------
// 2 s to connect and send, then 2 s for each part of the answer ("." while the daemon waits on the radio), 20 s in
// all: a stopped, swapped-out or wedged daemon costs a caller (the sleep hook) 2 s, never 40
static int client(int argc, char **argv, int quiet)
{
	char line[512] = "";
	for (int i = 0; i < argc; i++)
	{
		if (i) strncat(line, " ", sizeof line - strlen(line) - 1);
		strncat(line, argv[i], sizeof line - strlen(line) - 2);
	}
	strcat(line, "\n");
	signal(SIGPIPE, SIG_IGN);
	long long start = now_ms(), end = start + CLIENT_MS, cap = start + 20000;
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	snprintf(a.sun_path, sizeof a.sun_path, "%s", P_sock);
	int s;
	for (;;)
	{
		s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
		if (s < 0) return 3;
		long long left = end - now_ms();
		struct timeval tv = { left > 0 ? left / 1000 : 0, left > 0 ? left % 1000 * 1000 : 1000 };
		setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);	// (bounds connect() too, on a full backlog)
		if (connect(s, (struct sockaddr *)&a, sizeof a) == 0) break;
		int e = errno;
		close(s);
		// one starting (its lock taken, its socket not listening yet): a moment more
		if ((e == ENOENT || e == ECONNREFUSED) && now_ms() + 50 < end && lock_held()) { usleep(50000); continue; }
		if (!quiet) fprintf(stderr, "banana-netd: %s (%s)\n", e == ENOENT || e == ECONNREFUSED ? "not running" : "no answer", P_sock);
		return 3;
	}
	size_t n = strlen(line);
	if (write(s, line, n) != (ssize_t)n) { if (!quiet) fprintf(stderr, "banana-netd: no answer\n"); close(s); return 3; }
	static char buf[65536];
	size_t len = 0;
	end = now_ms() + CLIENT_MS;
	for (;;)
	{
		struct pollfd p = { s, POLLIN, 0 };
		long long left = (end < cap ? end : cap) - now_ms();
		int r = left > 0 ? poll(&p, 1, (int)left) : 0;
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) { if (!quiet) fprintf(stderr, "banana-netd: no answer\n"); close(s); return 3; }
		ssize_t k = read(s, buf + len, sizeof buf - 1 - len);
		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) break;
		end = now_ms() + CLIENT_MS;
		if (!len) { size_t d = 0; while (d < (size_t)k && buf[d] == '.') d++; memmove(buf, buf + d, k - d); k -= d; }	// (the dots)
		len += k;
		if (len == sizeof buf - 1) break;
	}
	close(s);
	buf[len] = 0;
	char *nl = strchr(buf, '\n');
	if (!nl) { if (!quiet) fprintf(stderr, "banana-netd: no answer\n"); return 3; }
	int code = atoi(buf);
	if (!quiet) fputs(nl + 1, stdout);
	return code;
}

int main(int argc, char **argv)
{
	if (!config())
	{
		fprintf(stderr, "banana-netd: a path over 107 bytes (BANANA_NETD_RUN, _CTRL, _SYSNET, _FAKE_NETLINK) or a bad interface name\n");
		return 2;
	}
	if (argc > 1 && !strcmp(argv[1], "ping")) { char *c[] = { "ping" }; return client(1, c, 1) == 0 ? 0 : 1; }
	if (argc > 1 && !strcmp(argv[1], "alive")) return lock_held() ? 0 : 1;
	if (argc > 2 && !strcmp(argv[1], "ctl")) return client(argc - 2, argv + 2, 0);
	if (argc > 1 && !strcmp(argv[1], "-d"))
	{
		int pf[2];
		if (pipe2(pf, O_CLOEXEC) < 0) return 1;
		pid_t p = fork();
		if (p < 0) return 1;
		if (p > 0)
		{
			char c = 0;
			close(pf[1]);
			if (read(pf[0], &c, 1) != 1) return 1;
			return c == 'R' || c == 'A' ? 0 : 1;
		}
		close(pf[0]);
		ready_fd = pf[1];
		setsid();
		if (chdir("/")) {}	// (not the caller's directory: an SD card's, kept busy for good by the daemon and its children)
		int nul = open("/dev/null", O_RDWR);
		if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); if (nul > 2) close(nul); }
		openlog("banana-netd", LOG_PID, LOG_DAEMON);
		use_syslog = 1;
		return daemon_main();
	}
	if (argc > 1 && strcmp(argv[1], "-f"))
	{
		fprintf(stderr, "usage: banana-netd [-f|-d] | ping | alive | ctl up|down|restart|reload|scan|status|state|sleep [unload]|wake\n");
		return 2;
	}
	foreground = 1;
	return daemon_main();
}
