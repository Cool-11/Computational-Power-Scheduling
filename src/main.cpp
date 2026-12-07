// 星环算力调度系统 —— 交互式调度器（C++17）
//
// 结构：每个工作流先做"机架级规划"（plan）：枚举若干候选机架，模拟整条链的
//       传输/拉取/运行成本与完工时间，取利润最大者作为 home 机架；再用
//       利润密度排序 + 每 tick 限流来挑选实际启动的作业。
//
// 协议：读 TICK t ne nq → 按序处理事件 → 回答对账 → 输出 ANS → 输出指令 → END 并刷新。

#include <bits/stdc++.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
using namespace std;

// OJ 的编译开关未知；显式要求 GCC 优化，避免"未加 -O2"时超时（不影响结果）。
#if defined(__GNUC__) && !defined(__clang__) && !defined(DBG)
#pragma GCC optimize("O2")
#endif


// ---- 快速输入：块缓冲 + 增量读取（交互题不能等 EOF，必须"要多少读多少"）。
// cin 的逐项格式化在这份数据上要花掉三分之一的时间，自己缓冲可省下来。
struct FastIn {
  static const int CAP = 1 << 16;
  char buf[CAP];
  int len = 0, pos = 0;
  bool atEnd = false;

  inline int gc() {
    if (pos >= len) {
#if defined(_WIN32)
      len = (int)_read(0, buf, CAP);
#else
      len = (int)::read(0, buf, CAP);
#endif
      pos = 0;
      if (len <= 0) {
        len = 0;
        atEnd = true;
        return -1;
      }
    }
    return (unsigned char)buf[pos++];
  }
  inline long long readInt() {
    int c = gc();
    while (c != -1 && c <= ' ') c = gc();
    bool neg = false;
    if (c == '-') {
      neg = true;
      c = gc();
    }
    long long v = 0;
    while (c >= '0' && c <= '9') {
      v = v * 10 + (c - '0');
      c = gc();
    }
    if (c != -1) --pos;
    return neg ? -v : v;
  }
  // 读单词：字母/数字/下划线（事件关键字、镜像十六进制串、模式串）
  inline void readWord(std::string& s) {
    int c = gc();
    while (c != -1 && c <= ' ') c = gc();
    s.clear();
    while (c > ' ') {
      s.push_back((char)c);
      c = gc();
    }
    if (c != -1) --pos;
  }
  bool eof() const { return atEnd && pos >= len; }
  FastIn& operator>>(int& x) {
    x = (int)readInt();
    return *this;
  }
  FastIn& operator>>(long long& x) {
    x = readInt();
    return *this;
  }
  FastIn& operator>>(std::string& s) {
    readWord(s);
    return *this;
  }
};

// ---- 实验开关（默认值即当前最优；-D 覆盖用于 A/B）
#ifndef ZOUT_W
#define ZOUT_W 1.0        // 机器选择里"离开主场机架要搬回输出"的权重
#endif
#ifndef QDELAY_ADM
#define QDELAY_ADM 0      // 1=准入计入排队等待（实测更差，保留对照）
#endif
#ifndef UTIL_ADM
#define UTIL_ADM 0        // 1=按占用率自适应门槛（实测更差，保留对照）
#endif
#ifndef UTIL_LO
#define UTIL_LO 0.45      // 占用率低于此值就放宽门槛
#endif
#ifndef UTIL_HI
#define UTIL_HI 0.72      // 高于此值就收紧
#endif
#ifndef REPLAN_SMART
#define REPLAN_SMART 0   // 1=按余量自适应调整重规划间隔（实测掉利润，保留对照）
#endif
#ifndef SPILL_LATE
#define SPILL_LATE 0    // 1=预计会逾期时允许放到任意机架（实测更差，保留作对照）
#endif
#ifndef PLAN_CHOICES
#define PLAN_CHOICES 6      // plan() 里实际模拟的候选机架数
#endif
#ifndef MARGIN_BASE
#define MARGIN_BASE 1.05    // 未开工工作流的收益/成本比要求
#endif
#ifndef MARGIN_PER_JOB
#define MARGIN_PER_JOB 0.055
#endif
#ifndef MARGIN_CAP
#define MARGIN_CAP 0.55
#endif
#ifndef SCORE_POW
#define SCORE_POW 0.9
#endif
#ifndef RR_SAFETY
#define RR_SAFETY 1.10  // 成本估算时对"真实时长/估计时长"再乘的安全系数
#endif
#ifndef IMG_HIT_BONUS
#define IMG_HIT_BONUS 0   // 机器缓存已含整个镜像时的额外优惠（钱）
#endif
#ifndef CAP_FIT
#define CAP_FIT 0     // 1=机架容量只统计"能装下最大作业"的机器
#endif
#ifndef ALT_HOME
#define ALT_HOME 0    // 1=允许作业落到 plan 的次优机架
#endif
#ifndef URG_K
#define URG_K 0.5        // 紧迫度加成幅度
#endif
#ifndef URG_TAU
#define URG_TAU 12.0     // 紧迫度衰减尺度（tick）
#endif
#ifndef STARTED_BONUS
#define STARTED_BONUS 1.3  // 已开工工作流的排序加成
#endif
#ifndef MARGIN_STARTED
#define MARGIN_STARTED 1.06  // 已开工工作流的收益/剩余成本门槛
#endif
#ifndef KILL_RATIO
#define KILL_RATIO 0.0   // >0 时，收益 < 剩余成本 × KILL_RATIO 就杀掉其运行中作业
#endif
#ifndef NEAR_D
#define NEAR_D 0     // >0 时，主场/输入机架都排不下，允许落到距主场 ≤ NEAR_D 的机架
#endif
#ifndef CONGEST_W
#define CONGEST_W 0.13   // plan 里对"该机架当前忙碌程度"的惩罚权重（×价值）
#endif
#ifndef CAND_PER_RACK
#define CAND_PER_RACK 2   // 每个机架里参与模拟的机器数
#endif
#ifndef ATTEMPTS_CAP
#define ATTEMPTS_CAP 165  // 每 tick 最多尝试多少个作业（限流能显著提升放置质量）
#endif
#ifndef PACK_W
#define PACK_W 0.015     // 机器选择里"优先空闲机器"的权重
#endif
#ifndef ALARM_W
#define ALARM_W 0.15     // 机器选择里"告警值高=风险"的权重
#endif
#ifndef HOME_PLAN_BONUS
#define HOME_PLAN_BONUS 0.025  // plan 里对当前主场机架的让价（占价值比例）
#endif
#ifndef FALLBACK_ALL
#define FALLBACK_ALL 0   // 1=主场/输入机架都排不下时，允许落到任意机架
#endif
#ifndef KILL_HOPELESS
#define KILL_HOPELESS 0  // 1=收益已不足以覆盖剩余成本时提前 KILL
#endif
#ifndef GATE2
#define GATE2 1.05       // 单个工作流"收益 ≥ 剩余成本 × GATE2"才继续投入
#endif
#ifndef RANK_PULL
#define RANK_PULL 0     // 1=plan 的粗排把"机架缓存里没有的镜像字节"计入
#endif
#ifndef CAP_MODE
#define CAP_MODE 0      // 0=按机架总核数算容量 1=按空闲核数 2=两者各半
#endif
#ifndef PLAN_MACH
#define PLAN_MACH 0     // 0=取核数最大的机器 1=取空闲核数最多的机器
#endif
#ifndef REPLAN_IDLE
#define REPLAN_IDLE 24      // 无进展时的重规划间隔（tick）
#endif
#ifndef REPLAN_ACTIVE
#define REPLAN_ACTIVE 4     // 有进展后的重规划间隔（tick）
#endif
using ll = long long;
const int INF = 1000000000;
const ll UNREACHABLE = LLONG_MAX / 4;
int T, D, N, R, M, K, L, I, P, W, E, Br, Ba, Bn, Ur, Un, now;
#ifdef TIMER
static double tPlanSum = 0, tSchedSum = 0, tNet = 0;
static double tEvent = 0, tLog = 0, tQuery = 0;
static int netCalls = 0, planCalls = 0;
#endif
#ifdef DBG
long long coreRun = 0, corePrep = 0, sumPrep = 0;
#endif
#ifdef TIMER
#include <chrono>
static double tPlan = 0, tSched = 0, tPullSim = 0, tSlack = 0;
static inline double tnow() {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
#endif
vector<int> price, rd, rnode, mr, mc, mm, par, quota, used, sz, freec, freem;
vector<char> mup, dcOnline, eup;
vector<vector<int>> imgs, anc, adj, rackMachines;
struct Edge {
  int a, b, w;
};
vector<Edge> edges;
vector<vector<ll>> dis;
vector<int> nodeDc;
vector<char> isRackNode;   // 该节点上挂了机架：Dijkstra 只关心这些点的距离
struct Cache {
  int cap = 0, sum = 0, n = 0;
  int q[402];                  // 访问顺序：q[0] 最久未使用，q[n-1] 最近使用
  bitset<400> has;
  void touch(int l) {
    int p = -1;
    if (has[l]) {
      for (int i = 0; i < n; ++i)
        if (q[i] == l) {
          p = i;
          break;
        }
    } else {
      has[l] = 1;
      sum += sz[l];
    }
    if (p >= 0) {
      for (int i = p; i + 1 < n; ++i) q[i] = q[i + 1];
      --n;
    }
    q[n++] = l;
    while (sum > cap && n > 0) {
      int a = q[0];
      for (int i = 0; i + 1 < n; ++i) q[i] = q[i + 1];
      --n;
      has[a] = 0;
      sum -= sz[a];
    }
  }
  void clear() {
    n = 0;
    sum = 0;
    has.reset();
  }
  // 只拷贝"实际用到的那段"，plan/选机里每次模拟都要复制一份
  void cloneFrom(const Cache& o) {
    cap = o.cap;
    sum = o.sum;
    n = o.n;
    memcpy(q, o.q, sizeof(int) * (size_t)o.n);
    has = o.has;
  }
};
vector<Cache> machine, rackc;
struct AC {
  array<int, 9> go{};
  int fail = 0;
  ll val = 0;
};
vector<AC> ac(1);
int hl[17], hr[17], hroot;
vector<ll> alarmScore;
vector<vector<ll>> hist;
struct Job {
  int id, w, c, m, e, img, s, zin, zout, state = 0, x = -1, start = 0, prep = 0,
                                         activePos = -1, out = -1;
  vector<int> pre;
  double tl = 0, es = 0;
};
struct Flow {
  int id, o, v, dl, a, done = 0, home = -1, home2 = -1, planned = -100,
                              plandone = -1;
  bool drop = false;
  vector<int> js;
  double score = 0, remcost = 0, cp = 0, planCost = 0, planCp = 0;
  double admitCost = 0;
  long long spent = 0;
};
vector<Job> jobs;
vector<int> activeJobs;
vector<ll> auditEs, auditTl;
vector<Flow> flows;
unordered_map<int, int> ji, wi;
vector<ll> bill, rate;
vector<pair<int, int>> undoQ;
vector<double> tenantRatio, rsum, rweight;
// 占用率反馈：平台闲着就多接单，快满了就收紧。比起"猜一个固定门槛"，
// 这直接对准了真正起作用的约束（容量），所以能同时适配 T=400 这种"时间短、我们拒太多"的数据。
double qDelay = 0.0;      // 实测：工作流从到达到首个作业启动的平均等待（tick）
double marginScale = 1.0;
ll capTotal = 0;          // 全平台核数
ll usedTotal = 0;         // 当前在跑核数

int ceildiv(int a, int b) { return a / b + (a % b != 0); }
int rackNodeCount = 0;
int maxEdgeW = 1;   // 最大边权：桶队列的窗口宽度

void net() {
#ifdef TIMER
  double _tn = tnow();
  ++netCalls;
#endif
  dis.assign(R, vector<ll>(R, UNREACHABLE));
  // 桶队列（dial）：边权是小整数，比二叉堆快；每个源只需要"所有机架节点都确定"即可停。
  static std::vector<std::vector<int>> bk;
  const int M1 = maxEdgeW + 1;
  bk.assign(M1, {});
  const ll scanMax = (ll)N * maxEdgeW + maxEdgeW + 1;
  vector<ll> d(N);
  vector<char> seenSettled(N);
  for (int r = 0; r < R; r++) {
    if (!dcOnline[rd[r]]) continue;
    std::fill(d.begin(), d.end(), UNREACHABLE);
    std::fill(seenSettled.begin(), seenSettled.end(), 0);
    for (int c = 0; c < M1; ++c) bk[c].clear();
    int left = rackNodeCount;
    int src = rnode[r];
    d[src] = 0;
    bk[0].push_back(src);
    ll cur = 0;
    while (left > 0) {
      while (bk[cur % M1].empty()) {
        ++cur;
        if (cur > scanMax) {
          left = 0;
          break;
        }
      }
      if (left == 0) break;
      int u = bk[cur % M1].back();
      bk[cur % M1].pop_back();
      if (d[u] < cur) continue;
      if (isRackNode[u] && !seenSettled[u]) {
        seenSettled[u] = 1;
        if (--left == 0) break;
      }
      for (int ee : adj[u]) {
        if (!eup[ee]) continue;
        const Edge& e = edges[ee];
        int v = e.a ^ e.b ^ u;
        if (!dcOnline[nodeDc[v]]) continue;
        ll nd = cur + e.w;
        if (nd < d[v]) {
          d[v] = nd;
          bk[nd % M1].push_back(v);
        }
      }
    }
    for (int s = 0; s < R; s++) dis[r][s] = d[rnode[s]];
  }
#ifdef TIMER
  tNet += tnow() - _tn;
#endif
}

void money(int o, ll v) {
  for (int a : anc[o]) bill[a] += v;
}
#ifdef DBG
double ratioSum = 0; int ratioN = 0;
double revSum = 0, spentSum = 0;
#endif

static inline double f_v_of(const Flow& f) { return (double)f.v; }

void release(int j, bool done) {
  auto& z = jobs[j];
  int x = z.x, o = flows[z.w].o;
  int last = activeJobs.back();
  activeJobs[z.activePos] = last;
  jobs[last].activePos = z.activePos;
  activeJobs.pop_back();
  z.activePos = -1;
  freec[x] += z.c;
  freem[x] += z.m;
  usedTotal -= z.c;
  flows[z.w].spent += 1LL * z.c * price[rd[mr[x]]] * (now - z.start);
  for (int a : anc[o]) {
    used[a] -= z.c;
    rate[a] -= 1LL * z.c * price[rd[mr[x]]];
  }
#ifdef DBG
  coreRun += 1LL * z.c * (now - z.start);
  corePrep += 1LL * z.c * z.prep;
  sumPrep += z.prep;
#endif
  if (done) {
    z.state = 2;
    z.out = mr[x];
    Flow& fl = flows[z.w];
    fl.done++;
#ifdef DBG
    if (fl.done == (int)fl.js.size() && fl.admitCost > 1 && fl.spent > 0) {
      ratioSum += fl.admitCost / (double)fl.spent;
      revSum += f_v_of(fl);
      spentSum += (double)fl.spent;
      ++ratioN;
    }
#endif
    int dur = now - z.start - z.prep;
    if (dur > 0) {
      double rr = double(dur) / z.e;
      rsum[o] += min(8., rr);
      rweight[o]++;
      tenantRatio[o] = (rsum[o] + 2.) / (rweight[o] + 2.);
    }
  } else
    z.state = 0;
}
pair<int, ll> transfer(const Job& z, int r) {
  int t = 0;
  ll cost = 0;
  auto add = [&](int s, int size) {
    if (s < 0 || s == r) return true;
    ll d = dis[r][s];
    if (d >= INF) return false;
    t = max(t, int(min<ll>(INF, d + ceildiv(size, Bn))));
    cost += 1LL * size * d * Un;
    return true;
  };
  if (!add(z.s, z.zin)) return {INF, 0};
  for (int p : z.pre)
    if (!add(jobs[p].out, jobs[p].zout)) return {INF, 0};
  return {t, cost};
}
pair<int, ll> pull(int im, int x, bool commit) {
  int r = mr[x], qr = 0, qa = 0;
  if (commit) {
    for (int l : imgs[im]) {
      if (machine[x].has[l])
        machine[x].touch(l);
      else {
        if (rackc[r].has[l]) {
          qa += sz[l];
          rackc[r].touch(l);
        } else {
          qr += sz[l];
          rackc[r].touch(l);
        }
        machine[x].touch(l);
      }
    }
  } else {
    // Simulate eviction within an image, including layers larger than a cache.
    Cache a, b;
    a.cloneFrom(machine[x]);
    b.cloneFrom(rackc[r]);
    for (int l : imgs[im]) {
      if (a.has[l])
        a.touch(l);
      else {
        if (b.has[l]) {
          qa += sz[l];
          b.touch(l);
        } else {
          qr += sz[l];
          b.touch(l);
        }
        a.touch(l);
      }
    }
  }
  return {max(0, ceildiv(qr, Br) + ceildiv(qa, Ba)), 1LL * qr * Ur};
}
void runjob(int j, int x) {
  auto& z = jobs[j];
  auto tr = transfer(z, mr[x]);
  auto pu = pull(z.img, x, true);
  z.prep = max(tr.first, pu.first);
  z.x = x;
  z.start = now;
  z.state = 1;
  z.activePos = activeJobs.size();
  activeJobs.push_back(j);
  int o = flows[z.w].o;
  flows[z.w].spent += tr.second + pu.second;
  money(o, tr.second + pu.second);
  freec[x] -= z.c;
  freem[x] -= z.m;
  usedTotal += z.c;
  for (int a : anc[o]) {
    used[a] += z.c;
    rate[a] += 1LL * z.c * price[rd[mr[x]]];
  }
}
ll slack(int j) {
  auto& f = flows[jobs[j].w];
  auditEs.resize(jobs.size());
  auditTl.resize(jobs.size());
  ll cp = 0;
  for (int u : f.js) {
    auto& z = jobs[u];
    auditEs[u] = 0;
    if (z.state == 2) continue;
    for (int p : z.pre)
      if (jobs[p].state != 2)
        auditEs[u] = max(auditEs[u], auditEs[p] + jobs[p].e);
    cp = max(cp, auditEs[u] + z.e);
  }
  for (auto it = f.js.rbegin(); it != f.js.rend(); ++it) {
    auto& z = jobs[*it];
    auditTl[*it] = z.state == 2 ? 0 : z.e;
  }
  for (auto it = f.js.rbegin(); it != f.js.rend(); ++it) {
    auto& z = jobs[*it];
    if (z.state == 2) continue;
    for (int p : z.pre)
      if (jobs[p].state != 2)
        auditTl[p] = max(auditTl[p], jobs[p].e + auditTl[*it]);
  }
  return cp - auditEs[j] - auditTl[j];
}
double revenue(const Flow& f, double finish) {
  int g = max(5, (f.dl - f.a) / 3);
  if (finish > T) return 0;
  return f.v * max(0., min(1., (f.dl + g - finish) / g));
}
int minprice;

static const double CONGEST_W_V = CONGEST_W;
static const double KILL_RATIO_V = KILL_RATIO;
static const double IMG_HIT_BONUS_V = IMG_HIT_BONUS;

#ifdef DBG
long long cntHomeNeg = 0, cntMargin = 0, cntGate = 0, cntNoFit = 0, cntStart = 0;
long long valHomeNeg = 0, valMargin = 0, valGate = 0;
#endif
void plan(Flow& f) {
#ifdef TIMER
  double _t0 = tnow();
  ++planCalls;
#endif
  double best = -1e100;
  int home = -1, second = -1;
  double secondS = -1e100;
  (void)second;
  double bc = 1e100, bcp = 0;
  double rr = tenantRatio[f.o];
  // Rank racks cheaply before simulating cache and dependency costs on two.
  ll cpuWork = 0;
  array<ll, 30> inputBytes{};
  vector<ll> pullAt(R, 0);
  // 严格成本下界：只统计"还没启动"的作业（运行+传输），供安全剪枝使用
  ll pendWork = 0;
  array<ll, 30> pendBytes{};
  uint32_t pendRacks = 0;
  for (int j : f.js) {
    const Job& z = jobs[j];
    if (z.state != 0) continue;
    pendWork += 1LL * z.c * z.e;
    if (z.s >= 0) {
      pendBytes[z.s] += z.zin;
      pendRacks |= uint32_t{1} << z.s;
    }
    for (int p : z.pre)
      if (jobs[p].state == 2) {
        pendBytes[jobs[p].out] += jobs[p].zout;
        pendRacks |= uint32_t{1} << jobs[p].out;
      }
  }
  uint32_t inputRacks = 0;
  for (int j : f.js) {
    const Job& z = jobs[j];
    if (z.state == 2) continue;
    cpuWork += 1LL * z.c * z.e;
    if (z.s >= 0) {
      inputBytes[z.s] += z.zin;
      inputRacks |= uint32_t{1} << z.s;
    }
    for (int p : z.pre)
      if (jobs[p].state == 2) {
        int source = jobs[p].out;
        inputBytes[source] += jobs[p].zout;
        inputRacks |= uint32_t{1} << source;
      }
  }
#if RANK_PULL
  for (int r = 0; r < R; ++r) {
    ll miss = 0;
    for (int j : f.js) {
      const Job& z = jobs[j];
      if (z.state == 2) continue;
      for (int l : imgs[z.img])
        if (!rackc[r].has[l]) miss += sz[l];
    }
    pullAt[r] = miss;
  }
#endif
  vector<pair<double, int>> choices;
  vector<double> lowerBound(R, 0);
  for (int r = 0; r < R; ++r)
    if (dcOnline[rd[r]]) {
      double lb = double(pendWork) * price[rd[r]] * rr;
      for (uint32_t sources = pendRacks & ~(uint32_t{1} << r); sources;
           sources &= sources - 1) {
        int source = __builtin_ctz(sources);
        ll distance = dis[r][source];
        if (distance < INF) lb += double(pendBytes[source]) * distance * Un;
      }
      lowerBound[r] = lb;
      double cost = double(cpuWork) * price[rd[r]] * rr;
      bool reachable = true;
      for (uint32_t sources = inputRacks & ~(uint32_t{1} << r); sources;
           sources &= sources - 1) {
        int source = __builtin_ctz(sources);
        ll distance = dis[r][source];
        if (distance >= INF) {
          reachable = false;
          break;
        }
        cost += double(inputBytes[source]) * distance * Un;
      }
      if (!reachable) continue;
#if RANK_PULL
      cost += double(pullAt[r]) * Ur;
#endif
      if (r == f.home) cost *= .9;
      choices.emplace_back(cost, r);
    }
  sort(choices.begin(), choices.end());
  if (choices.size() > PLAN_CHOICES) choices.resize(PLAN_CHOICES);
  for (auto choice : choices) {
    int r = choice.second;
    // 安全剪枝：收益 ≤ 价值，成本 ≥ 下界 ⇒ 该候选的得分 ≤ v*(1+主场让价) - 下界。
    // 若这个上界已不如当前最优，而后续候选成本更高，则不必再模拟。
    if ((double)f.v * (1. + HOME_PLAN_BONUS) - lowerBound[r] <= best) break;
    if (!dcOnline[rd[r]]) continue;
    int x = -1;
    for (int a : rackMachines[r]) {
      if (!mup[a]) continue;
#if PLAN_MACH == 1
      if (x < 0 || freec[a] > freec[x]) x = a;
#else
      if (x < 0 || mc[a] > mc[x]) x = a;
#endif
    }
    if (x < 0) continue;
    Cache ma, ra;
    ma.cloneFrom(machine[x]);
    ra.cloneFrom(rackc[r]);
    double cost = 0, cp = 0, work = 0;
    bool valid = true;
    for (int j : f.js) {
      auto& z = jobs[j];
      z.es = 0;
      if (z.state == 2) continue;
      double dt = 0;
      if (z.state == 1) {
        dt =
            max(z.e * rr * .25, max(z.e * rr, (now - z.start - z.prep) * 1.35) +
                                    z.prep - (now - z.start));
        cost += dt * z.c * price[rd[mr[z.x]]];
      } else {
        if (mc[x] < z.c || mm[x] < z.m) {
          valid = false;
          break;
        }
        int tr = 0;
        ll tc = 0;
        auto add = [&](int s, int size) {
          if (s < 0 || s == r) return;
          ll d = dis[r][s];
          if (d >= INF) {
            valid = false;
            return;
          }
          tr = max(tr, int(min<ll>(INF, d + ceildiv(size, Bn))));
          tc += 1LL * size * d * Un;
        };
        add(z.s, z.zin);
        for (int p : z.pre)
          if (jobs[p].state == 2)
            add(jobs[p].out, jobs[p].zout);
          else if (jobs[p].state == 1)
            add(mr[jobs[p].x], jobs[p].zout);
        int qr = 0, qa = 0;
        for (int l : imgs[z.img]) {
          if (ma.has[l])
            ma.touch(l);
          else {
            if (ra.has[l]) {
              qa += sz[l];
              ra.touch(l);
            } else {
              qr += sz[l];
              ra.touch(l);
            }
            ma.touch(l);
          }
        }
        int prep = max(tr, ceildiv(qr, Br) + ceildiv(qa, Ba));
        dt = z.e * rr * RR_SAFETY + prep;
        cost += tc + 1LL * qr * Ur + dt * z.c * price[rd[r]];
      }
      for (int p : z.pre)
        if (jobs[p].state != 2) z.es = max(z.es, jobs[p].es);
      z.es += dt;
      cp = max(cp, z.es);
      work += dt * z.c;
    }
    if (!valid) continue;
    int cap = 0, capfree = 0;
    (void)capfree;
#if CAP_FIT
    int bigC = 0;
    for (int j : f.js)
      if (jobs[j].state != 2) bigC = max(bigC, jobs[j].c);
    for (int a : rackMachines[r])
      if (mup[a] && mc[a] >= bigC) {
        cap += mc[a];
        capfree += freec[a];
      }
#else
    for (int a : rackMachines[r])
      if (mup[a]) {
        cap += mc[a];
        capfree += freec[a];
      }
#endif
#if CAP_MODE == 1
    cap = capfree;
#elif CAP_MODE == 2
    cap = (cap + capfree) / 2;
#endif
    cp = max(cp, work / max(1, cap));
    double rev = revenue(f, now + cp);
    double profit = rev - cost;
    double s = profit;
    if (CONGEST_W_V > 0) {
      int busy = 0;
      for (int a : rackMachines[r]) busy += mc[a] - freec[a];
      double load = cap > 0 ? double(busy) / double(cap) : 1.;
      s -= CONGEST_W_V * load * f.v;
    }
    if (r == f.home) s += f.v * HOME_PLAN_BONUS;
    if (r != home && s > secondS) {
      secondS = s;
      second = r;
    }
    if (s > best) {
      best = s;
      home = r;
      bc = cost;
      bcp = cp;
    }
  }
  f.home = home;
#if ALT_HOME
  {
    int h2 = second;
    if (h2 == home) h2 = -1;
    f.home2 = h2;
  }
#endif
  f.planCost = bc;
  f.planCp = bcp;
  f.planned = now;
  f.plandone = f.done;
#ifdef TIMER
  tPlan += tnow() - _t0;
#endif
}
void schedule(string& out) {
  if (UTIL_ADM && capTotal > 0 && (now & 3) == 0) {
    double util = (double)usedTotal / (double)capTotal;
    if (util < UTIL_LO) marginScale = max(0.70, marginScale * 0.96);
    else if (util > UTIL_HI) marginScale = min(1.40, marginScale * 1.04);
  }
#ifdef TIMER
  double _ts = tnow();
#endif
  vector<double> live(K, 0);
  for (int j : activeJobs) {
    const Job& z = jobs[j];
    live[flows[z.w].o] +=
        min(8., max(0., double(now - z.start - z.prep) / z.e));
  }
  for (int o = 0; o < K; o++)
    tenantRatio[o] = (rsum[o] + 3. + live[o]) / (rweight[o] + 2.);
  vector<int> order;
  int commands = 0;
  for (int i = 0; i < (int)flows.size(); i++) {
    auto& f = flows[i];
    if (f.drop || f.done == (int)f.js.size()) continue;
    if (now >= f.dl + max(5, (f.dl - f.a) / 3) || now >= T) {
      for (int j : f.js)
        if (jobs[j].state == 1) {
          if (commands >= 19900) return;
          commands++;
          out += "KILL " + to_string(jobs[j].id) + "\n";
          release(j, false);
        }
      // No DROP is needed: keeping this workflow ineligible internally
      // suffices.
      f.drop = true;
      continue;
    }
    int replanGap = REPLAN_IDLE;
    if (REPLAN_SMART && f.planned >= 0) {
      double room = (double)f.dl - now - f.planCp;
      if (room > 25.) replanGap = REPLAN_IDLE * 2;
      else if (room < 6.) replanGap = REPLAN_ACTIVE + 4;
    }
    if (now - f.planned >= replanGap ||
        (f.done != f.plandone && now - f.planned >= REPLAN_ACTIVE) || f.planned < 0 ||
        (f.home >= 0 && !dcOnline[rd[f.home]]))
      plan(f);
    // More dependencies mean more chances to miss the predicted finish time.
    // Once work has completed, compare against the cost of the remaining jobs.
    double margin = f.done ? MARGIN_STARTED : MARGIN_BASE + min(MARGIN_CAP, MARGIN_PER_JOB * f.js.size());
    if (f.home < 0) {
#ifdef DBG
      ++cntHomeNeg; valHomeNeg += f.v;
#endif
      continue;
    }
    if (revenue(f, f.planned + f.planCp + (QDELAY_ADM ? qDelay : 0.)) <
        f.planCost * margin * (UTIL_ADM ? marginScale : 1.)) {
#ifdef DBG
      ++cntMargin; valMargin += f.v;
#endif
      continue;
    }
    double cost = 0, work = 0, cp = 0;
    double rr = tenantRatio[f.o];
    for (auto it = f.js.rbegin(); it != f.js.rend(); ++it) {
      auto& z = jobs[*it];
      z.tl = z.state == 2
                 ? 0
                 : max(0.5, z.e * rr +
                                (z.state == 1 ? z.prep - (now - z.start) : 1.));
    }
    for (auto it = f.js.rbegin(); it != f.js.rend(); ++it) {
      auto& z = jobs[*it];
      if (z.state == 2) continue;
      double dt = z.state == 1
                      ? max(z.e * rr * .25,
                            max(z.e * rr, (now - z.start - z.prep) * 1.35) +
                                z.prep - (now - z.start))
                      : z.e * rr * RR_SAFETY + 1.;
      cp = max(cp, z.tl);
      for (int p : z.pre)
        if (jobs[p].state != 2) {
          auto& b = jobs[p];
          double base =
              b.state == 1
                  ? max(b.e * rr * .25,
                        max(b.e * rr, (now - b.start - b.prep) * 1.35) +
                            b.prep - (now - b.start))
                  : b.e * rr + 1.;
          b.tl = max(b.tl, base + z.tl);
        }
      work += z.c * dt;
      if (z.state == 0) cost += z.c * minprice * (z.e * rr * RR_SAFETY + 1.);
    }
    f.cp = cp;
    f.remcost = cost;
    double v = revenue(f, now + cp);
    if (v < cost * GATE2) {
#ifdef DBG
      ++cntGate; valGate += f.v;
#endif
      continue;
    }
    if (KILL_RATIO_V > 0 && f.done < (int)f.js.size() &&
        v < cost * KILL_RATIO_V) {
      bool any = false;
      for (int j : f.js)
        if (jobs[j].state == 1) {
          if (commands >= 19900) break;
          commands++;
          out += "KILL " + to_string(jobs[j].id) + "\n";
          release(j, false);
          any = true;
        }
      if (any) {
        f.drop = true;
        continue;
      }
    }
    f.score = max(0., v - max(cost, f.planCost)) / pow(max(1., work), SCORE_POW);
    double left = f.dl - now - cp;
    f.score *= (1. + URG_K * exp(-max(0., left) / URG_TAU)) *
               (f.done > 0 ? STARTED_BONUS : 1.);
    order.push_back(i);
  }
  sort(order.begin(), order.end(),
       [](int a, int b) { return flows[a].score > flows[b].score; });
  int attempts = 0;
  for (int fi : order) {
    auto& f = flows[fi];
    int head = INF;
    for (int a : anc[f.o]) head = min(head, quota[a] - used[a]);
    if (head <= 0) continue;
    for (int j : f.js) {
      auto& z = jobs[j];
      if (z.state || z.c > head) continue;
      bool ready = true;
      for (int p : z.pre)
        if (jobs[p].state != 2) {
          ready = false;
          break;
        }
      if (!ready) continue;
      if (++attempts > ATTEMPTS_CAP) return;
      int bx = -1;
      double best = 1e100;
      ll chosenCost = 0;
      double chosenDt = 0;
      // First select a few fitting machines per rack by cache hits and packing.
      uint32_t racks = uint32_t{1} << f.home;
      if (z.s >= 0) racks |= uint32_t{1} << z.s;
      for (int p : z.pre) racks |= uint32_t{1} << jobs[p].out;
#if ALT_HOME
      if (f.home2 >= 0) racks |= uint32_t{1} << f.home2;
#endif
      if (SPILL_LATE && f.cp > 0 && now + f.cp > f.dl)
        racks = (R >= 32) ? ~uint32_t{0} : ((uint32_t{1} << R) - 1);
#if FALLBACK_ALL
      racks = (R >= 32) ? ~uint32_t{0} : ((uint32_t{1} << R) - 1);
#endif
#if NEAR_D > 0
      for (int r2 = 0; r2 < R; ++r2)
        if (dis[f.home][r2] <= NEAR_D) racks |= uint32_t{1} << r2;
#endif
      for (; racks; racks &= racks - 1) {
        int r = __builtin_ctz(racks);
        if (!dcOnline[rd[r]]) continue;
        auto tr = transfer(z, r);
        if (tr.first == INF) continue;
        const pair<double, int> noMachine{1e100, -1};
        static pair<double, int> candBuf[CAND_PER_RACK];
        for (int ci = 0; ci < CAND_PER_RACK; ++ci) candBuf[ci] = noMachine;
        for (int x : rackMachines[r])
          if (mup[x] && freec[x] >= z.c && freem[x] >= z.m) {
            int miss = 0, reg = 0;
            for (int l : imgs[z.img])
              if (!machine[x].has[l]) {
                miss += sz[l];
                if (!rackc[r].has[l]) reg += sz[l];
              }
            double s =
                1LL * reg * Ur +
                z.c * price[rd[r]] *
                    max(tr.first, ceildiv(reg, Br) + ceildiv(miss - reg, Ba));
            s += PACK_W * (freec[x] - z.c);
            pair<double, int> candidate{s, x};
            for (int ci = 0; ci < CAND_PER_RACK; ++ci) {
              if (candidate < candBuf[ci]) {
                for (int cj = CAND_PER_RACK - 1; cj > ci; --cj)
                  candBuf[cj] = candBuf[cj - 1];
                candBuf[ci] = candidate;
                break;
              }
            }
          }
        for (int ci = 0; ci < CAND_PER_RACK; ++ci) {
          const auto& candidate = candBuf[ci];
          int x = candidate.second;
          if (x < 0) break;
          auto pu = pull(z.img, x, false);
          int prep = max(tr.first, pu.first);
          double dt = prep + z.e * tenantRatio[f.o];
          double cost = tr.second + pu.second + z.c * price[rd[r]] * dt;
          double finish =
              now + dt + max(0., z.tl - z.e * tenantRatio[f.o] - 1.);
          double lost = max(0., revenue(f, now + f.cp) - revenue(f, finish));
          double s = cost + lost + dt * z.c * minprice * .25;
          if (IMG_HIT_BONUS_V != 0) {
            bool warm = true;
            for (int l : imgs[z.img])
              if (!machine[x].has[l]) {
                warm = false;
                break;
              }
            if (warm) s -= IMG_HIT_BONUS_V;
          }
          if (r != f.home)
            s += ZOUT_W * 1LL * z.zout * Un *
                 max(1LL, min<ll>(INF, dis[r][f.home]));
          // Smooth alarms are a risk signal; do not ban busy but healthy
          // machines.
          s += min(3., alarmScore[x] / 100.) * z.c * minprice * dt * ALARM_W;
          if (s < best) {
            best = s;
            bx = x;
            chosenCost = cost;
            chosenDt = dt;
          }
        }
      }
      if (bx < 0) {
#ifdef DBG
        ++cntNoFit;
#endif
        continue;
      }
      double finish =
          now + chosenDt + max(0., z.tl - z.e * tenantRatio[f.o] - 1.);
      double future =
          max(0., f.remcost - z.c * minprice * (z.e * tenantRatio[f.o] + 1.));
      if (revenue(f, finish) < chosenCost + future) continue;
      if (commands >= 19900) return;
      commands++;
      if (f.admitCost <= 0) {
        f.admitCost = f.planCost;
        qDelay = qDelay * .9 + (double)(now - f.a) * .1;
      }
      out += "RUN " + to_string(z.id) + " " + to_string(bx) + "\n";
#ifdef DBG
      ++cntStart;
#endif
      runjob(j, bx);
      head -= z.c;
    }
  }
#ifdef TIMER
  tSched += tnow() - _ts;
  tPlanSum = tPlan; tSchedSum = tSched;
#endif
}
int main() {
  static FastIn in;
#ifdef TIMER
  double tStartAll = std::chrono::duration<double>(
                         std::chrono::steady_clock::now().time_since_epoch())
                         .count();
#endif
  in >> T >> D >> N >> R >> M >> K >> L >> I >> P >> W >> E;
  if (in.eof()) return 0;
  in >> Br >> Ba >> Bn >> Ur >> Un;
  price.resize(D);
  for (int& v : price) in >> v;
  minprice = *min_element(price.begin(), price.end());
  rd.resize(R);
  rnode.resize(R);
  rackc.resize(R);
  for (int r = 0; r < R; r++) in >> rd[r] >> rnode[r] >> rackc[r].cap;
  mr.resize(M);
  mc.resize(M);
  mm.resize(M);
  machine.resize(M);
  rackMachines.resize(R);
  for (int x = 0; x < M; x++) {
    in >> mr[x] >> mc[x] >> mm[x] >> machine[x].cap;
    rackMachines[mr[x]].push_back(x);
  }
  freec = mc;
  freem = mm;
  capTotal = 0;
  for (int x = 0; x < M; ++x) capTotal += mc[x];
  mup.assign(M, 1);
  dcOnline.assign(D, 1);
  eup.assign(E, 1);
  edges.resize(E);
  adj.resize(N);
  for (int e = 0; e < E; e++) {
    auto& v = edges[e];
    in >> v.a >> v.b >> v.w;
    adj[v.a].push_back(e);
    adj[v.b].push_back(e);
  }
  par.resize(K);
  quota.resize(K);
  used.assign(K, 0);
  bill.assign(K, 0);
  rate.assign(K, 0);
  anc.resize(K);
  for (int i = 0; i < K; i++) in >> par[i] >> quota[i];
  for (int i = 0; i < K; i++)
    for (int a = i; a != -1; a = par[a]) anc[i].push_back(a);
  sz.resize(L);
  for (int& v : sz) in >> v;
  imgs.resize(I);
  for (auto& v : imgs) {
    int k;
    in >> k;
    v.resize(k);
    for (int& l : v) in >> l;
  }
  priority_queue<pair<ll, int>, vector<pair<ll, int>>, greater<pair<ll, int>>>
      hq;
  for (int i = 0; i < 9; i++) {
    ll f;
    in >> f;
    hq.push({f, i});
  }
  for (int i = 9; i < 17; i++) {
    auto a = hq.top();
    hq.pop();
    auto b = hq.top();
    hq.pop();
    hl[i] = a.second;
    hr[i] = b.second;
    hq.push({a.first + b.first, i});
  }
  hroot = 16;
  for (int i = 0; i < P; i++) {
    string s;
    ll w;
    in >> s >> w;
    int u = 0;
    for (char ch : s) {
      int c = ch - 'a';
      if (!ac[u].go[c]) {
        int v = ac.size();
        ac[u].go[c] = v;
        ac.emplace_back();
      }
      u = ac[u].go[c];
    }
    ac[u].val += w;
  }
  queue<int> q;
  for (int c = 0; c < 9; c++)
    if (ac[0].go[c]) q.push(ac[0].go[c]);
  while (!q.empty()) {
    int u = q.front();
    q.pop();
    ac[u].val += ac[ac[u].fail].val;
    for (int c = 0; c < 9; c++) {
      int v = ac[u].go[c];
      if (v) {
        ac[v].fail = ac[ac[u].fail].go[c];
        q.push(v);
      } else
        ac[u].go[c] = ac[ac[u].fail].go[c];
    }
  }
  alarmScore.assign(M, 0);
  hist.assign(W + 1, vector<ll>(M));
  tenantRatio.assign(K, 1.);
  rsum.assign(K, 0);
  rweight.assign(K, 0);
  nodeDc.resize(N);
  for (int d = 0; d < D; ++d)
    for (int u = d * N / D; u < (d + 1) * N / D; ++u) nodeDc[u] = d;
  maxEdgeW = 1;
  for (int e = 0; e < E; ++e) maxEdgeW = max(maxEdgeW, edges[e].w);
  isRackNode.assign(N, 0);
  for (int r = 0; r < R; ++r)
    if (!isRackNode[rnode[r]]) {
      isRackNode[rnode[r]] = 1;
      ++rackNodeCount;
    }
  net();
  jobs.reserve(60000);
  flows.reserve(15000);
  ji.reserve(80000);
  for (int tick = 1; tick <= T; tick++) {
    string s;
    int ne, nq;
    in >> s >> now >> ne >> nq;
    if (s != "TICK") break;
    for (int a = 0; a < K; a++) bill[a] += rate[a];
    int slot = now % (W + 1), expired = (now - W) % (W + 1);
    if (now > W)
      for (int x = 0; x < M; x++) alarmScore[x] -= hist[expired][x];
    fill(hist[slot].begin(), hist[slot].end(), 0);
    bool dirty = false;
#ifdef TIMER
    double _te = tnow();
    double _tl = 0;
#endif
    for (int ev = 0; ev < ne; ev++) {
      in >> s;
      int x;
      if (s == "DONE") {
        in >> x;
        release(ji.at(x), true);
      } else if (s == "FAIL") {
        in >> x;
        for (size_t i = 0; i < activeJobs.size();) {
          int j = activeJobs[i];
          if (jobs[j].x == x)
            release(j, false);
          else
            ++i;
        }
        mup[x] = 0;
        machine[x].clear();
      } else if (s == "UP") {
        in >> x;
        mup[x] = 1;
        machine[x].clear();
      } else if (s == "DCDOWN" || s == "DCUP") {
        in >> x;
        dcOnline[x] = s == "DCUP";
        dirty = true;
      } else if (s == "LDOWN" || s == "LUP") {
        in >> x;
        eup[x] = s == "LUP";
        dirty = true;
      } else if (s == "QUOTA") {
        int v;
        in >> x >> v;
        undoQ.push_back({x, quota[x]});
        quota[x] = v;
      } else if (s == "UNDO") {
        in >> x;
        while (x--) {
          auto a = undoQ.back();
          undoQ.pop_back();
          quota[a.first] = a.second;
        }
      } else if (s == "LOG") {
        int b;
        string h;
#ifdef TIMER
        double _t0l = tnow();
#endif
        in >> x >> b >> h;
        int node = hroot, u = 0, nibble = 0;
        ll v = 0;
        for (int k = 0; k < b; k++) {
          if ((k & 3) == 0) {
            unsigned char ch = h[k / 4];
            nibble = ch <= '9' ? ch - '0' : (ch | 32) - 'a' + 10;
          }
          node = (nibble & (8 >> (k & 3))) ? hr[node] : hl[node];
          if (node < 9) {
            u = ac[u].go[node];
            v += ac[u].val;
            node = hroot;
          }
        }
        hist[slot][x] += v;
        alarmScore[x] += v;
#ifdef TIMER
        _tl += tnow() - _t0l;
#endif
      } else if (s == "WF") {
        Flow f;
        int n;
        in >> f.id >> f.o >> f.v >> f.dl >> n;
        f.a = now;
        int fi = flows.size();
        wi[f.id] = fi;
        for (int k = 0; k < n; k++) {
          Job z;
          int np;
          in >> z.id >> z.c >> z.m >> z.e >> z.img >> z.s >> z.zin >> z.zout >>
              np;
          z.w = fi;
          for (int a = 0; a < np; a++) {
            int id;
            in >> id;
            z.pre.push_back(ji.at(id));
          }
          ji[z.id] = jobs.size();
          f.js.push_back(jobs.size());
          jobs.push_back(move(z));
        }
        flows.push_back(move(f));
      }
    }
#ifdef TIMER
    tEvent += tnow() - _te;
    tLog += _tl;
#endif
    if (dirty) net();
#ifdef TIMER
    double _tq = tnow();
#endif
    string out = "ANS";
    for (int a = 0; a < nq; a++) {
      in >> s;
      int x, y;
      in >> x;
      ll ans = 0;
      if (s == "BILL")
        ans = bill[x];
      else if (s == "HEAD") {
        ans = LLONG_MAX;
        for (int b : anc[x]) ans = min(ans, (ll)quota[b] - used[b]);
      } else if (s == "ROUTE") {
        in >> y;
        ans = dis[x][y] == UNREACHABLE ? -1 : dis[x][y];
      } else if (s == "ALARM")
        ans = alarmScore[x];
      else if (s == "CACHE")
        ans = machine[x].sum;
      else if (s == "RCACHE")
        ans = rackc[x].sum;
      else if (s == "SLACK")
        ans = slack(ji.at(x));
      out += " " + to_string(ans);
    }
#ifdef TIMER
    tQuery += tnow() - _tq;
#endif
    out += '\n';
    schedule(out);
    out += "END\n";
    cout << out << flush;
#ifdef DBG
#ifdef TIMER
    if (now == T) {
      long long doneV = 0, doneN = 0, stuckV = 0, stuckN = 0;
      for (auto& f : flows) {
        if (f.done == (int)f.js.size()) { doneV += f.v; ++doneN; }
        else { stuckV += f.v; ++stuckN; }
      }
      fprintf(stderr,
              "DBG flows=%zu done=%lld(doneV=%lld) stuck=%lld(stuckV=%lld) "
              "homeNeg=%lld(val=%lld) margin=%lld(val=%lld) gate=%lld(val=%lld) "
              "noFit=%lld starts=%lld\n",
              flows.size(), doneN, doneV, stuckN, stuckV,
              cntHomeNeg, valHomeNeg, cntMargin, valMargin, cntGate, valGate,
              cntNoFit, cntStart);
      fprintf(stderr, "TIMER plan=%.3f(%d) sched=%.3f net=%.3f(%d) ev=%.3f(其中log %.3f) q=%.3f total=%.3f\n",
              tPlanSum, planCalls, tSchedSum, tNet, netCalls, tEvent, tLog, tQuery,
              std::chrono::duration<double>(
                  std::chrono::steady_clock::now().time_since_epoch())
                  .count() - tStartAll);
      fprintf(stderr, "DBG est/actual=%.2f (n=%d) 完成收益=%.0f 实付=%.0f\n",
              ratioN ? ratioSum / ratioN : 0., ratioN, revSum, spentSum);
      fprintf(stderr, "DBG coreRun=%lld corePrep=%lld (prep %.1f%%) avgPrep=%.2f\n",
              coreRun, corePrep,
              coreRun ? 100.0 * double(corePrep) / double(coreRun + corePrep) : 0.,
              cntStart ? double(sumPrep) / double(cntStart) : 0.);
    }
#endif
#endif
  }
}
