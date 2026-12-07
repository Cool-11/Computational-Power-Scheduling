// 参考实现（外部题解，OJ 实测 79/100）——仅用于本地对比与改造基线。
// 结构：工作流级规划 plan() → 机架级容量建模 → 按利润密度排序执行。
#include <bits/stdc++.h>
using namespace std;
using ll = long long;
const int INF = 1000000000;
const ll UNREACHABLE = LLONG_MAX / 4;
int T, D, N, R, M, K, L, I, P, W, E, Br, Ba, Bn, Ur, Un, now;
vector<int> price, rd, rnode, mr, mc, mm, par, quota, used, sz, freec, freem;
vector<char> mup, dcOnline, eup;
vector<vector<int>> imgs, anc, adj, rackMachines;
struct Edge {
  int a, b, w;
};
vector<Edge> edges;
vector<vector<ll>> dis;
vector<int> nodeDc;
struct Cache {
  int cap = 0, sum = 0;
  vector<int> q;
  bitset<400> has;
  void touch(int l) {
    if (has[l]) {
      auto it = find(q.begin(), q.end(), l);
      q.erase(it);
    } else {
      has[l] = 1;
      sum += sz[l];
    }
    q.push_back(l);
    while (sum > cap) {
      int a = q.front();
      q.erase(q.begin());
      has[a] = 0;
      sum -= sz[a];
    }
  }
  void clear() {
    q.clear();
    sum = 0;
    has.reset();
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
  int id, o, v, dl, a, done = 0, home = -1, planned = -100, plandone = -1;
  bool drop = false;
  vector<int> js;
  double score = 0, remcost = 0, cp = 0, planCost = 0, planCp = 0;
};
vector<Job> jobs;
vector<int> activeJobs;
vector<ll> auditEs, auditTl;
vector<Flow> flows;
unordered_map<int, int> ji, wi;
vector<ll> bill, rate;
vector<pair<int, int>> undoQ;
vector<double> tenantRatio, rsum, rweight;
int ceildiv(int a, int b) { return a / b + (a % b != 0); }
void net() {
  dis.assign(R, vector<ll>(R, UNREACHABLE));
  for (int r = 0; r < R; r++) {
    if (!dcOnline[rd[r]]) continue;
    vector<ll> d(N, UNREACHABLE);
    priority_queue<pair<ll, int>, vector<pair<ll, int>>, greater<pair<ll, int>>>
        q;
    d[rnode[r]] = 0;
    q.push({0, rnode[r]});
    while (!q.empty()) {
      auto [dd, u] = q.top();
      q.pop();
      if (dd != d[u]) continue;
      for (int ee : adj[u]) {
        if (!eup[ee]) continue;
        auto& e = edges[ee];
        int v = e.a ^ e.b ^ u;
        if (!dcOnline[nodeDc[v]]) continue;
        if (d[v] > dd + e.w) {
          d[v] = dd + e.w;
          q.push({d[v], v});
        }
      }
    }
    for (int s = 0; s < R; s++) dis[r][s] = d[rnode[s]];
  }
}
void money(int o, ll v) {
  for (int a : anc[o]) bill[a] += v;
}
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
  for (int a : anc[o]) {
    used[a] -= z.c;
    rate[a] -= 1LL * z.c * price[rd[mr[x]]];
  }
  if (done) {
    z.state = 2;
    z.out = mr[x];
    flows[z.w].done++;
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
    Cache a = machine[x], b = rackc[r];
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
  money(o, tr.second + pu.second);
  freec[x] -= z.c;
  freem[x] -= z.m;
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
void plan(Flow& f) {
  double best = -1e100;
  int home = -1;
  double bc = 1e100, bcp = 0;
  double rr = tenantRatio[f.o];
  // Rank racks cheaply before simulating cache and dependency costs on two.
  ll cpuWork = 0;
  array<ll, 30> inputBytes{};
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
  vector<pair<double, int>> choices;
  for (int r = 0; r < R; ++r)
    if (dcOnline[rd[r]]) {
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
      if (r == f.home) cost *= .9;
      choices.emplace_back(cost, r);
    }
  sort(choices.begin(), choices.end());
  if (choices.size() > 2) choices.resize(2);
  for (auto choice : choices) {
    int r = choice.second;
    if (!dcOnline[rd[r]]) continue;
    int x = -1;
    for (int a : rackMachines[r])
      if (mup[a] && (x < 0 || mc[a] > mc[x])) x = a;
    if (x < 0) continue;
    Cache ma = machine[x], ra = rackc[r];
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
        dt = z.e * rr + prep;
        cost += tc + 1LL * qr * Ur + dt * z.c * price[rd[r]];
      }
      for (int p : z.pre)
        if (jobs[p].state != 2) z.es = max(z.es, jobs[p].es);
      z.es += dt;
      cp = max(cp, z.es);
      work += dt * z.c;
    }
    if (!valid) continue;
    int cap = 0;
    for (int a : rackMachines[r])
      if (mup[a]) cap += mc[a];
    cp = max(cp, work / max(1, cap));
    double rev = revenue(f, now + cp);
    double profit = rev - cost;
    double s = profit;
    if (r == f.home) s += f.v * .025;
    if (s > best) {
      best = s;
      home = r;
      bc = cost;
      bcp = cp;
    }
  }
  f.home = home;
  f.planCost = bc;
  f.planCp = bcp;
  f.planned = now;
  f.plandone = f.done;
}
void schedule(string& out) {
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
    if (now - f.planned >= 24 ||
        (f.done != f.plandone && now - f.planned >= 4) || f.planned < 0 ||
        (f.home >= 0 && !dcOnline[rd[f.home]]))
      plan(f);
    // More dependencies mean more chances to miss the predicted finish time.
    // Once work has completed, compare against the cost of the remaining jobs.
    double margin = f.done ? 1.06 : 1.45 + min(.55, .055 * f.js.size());
    if (f.home < 0 || revenue(f, f.planned + f.planCp) < f.planCost * margin)
      continue;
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
                      : z.e * rr + 1.;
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
      if (z.state == 0) cost += z.c * minprice * (z.e * rr + 1.);
    }
    f.cp = cp;
    f.remcost = cost;
    double v = revenue(f, now + cp);
    if (v < cost * 1.05) continue;
    f.score = max(0., v - max(cost, f.planCost)) / pow(max(1., work), 0.9);
    double left = f.dl - now - cp;
    f.score *= (1. + .5 * exp(-max(0., left) / 12.)) * (f.done > 0 ? 1.3 : 1.);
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
      if (++attempts > 1800) return;
      int bx = -1;
      double best = 1e100;
      ll chosenCost = 0;
      double chosenDt = 0;
      // First select a few fitting machines per rack by cache hits and packing.
      uint32_t racks = uint32_t{1} << f.home;
      if (z.s >= 0) racks |= uint32_t{1} << z.s;
      for (int p : z.pre) racks |= uint32_t{1} << jobs[p].out;
      for (; racks; racks &= racks - 1) {
        int r = __builtin_ctz(racks);
        if (!dcOnline[rd[r]]) continue;
        auto tr = transfer(z, r);
        if (tr.first == INF) continue;
        const pair<double, int> noMachine{1e100, -1};
        array<pair<double, int>, 2> candidates{noMachine, noMachine};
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
            s += .015 * (freec[x] - z.c);
            pair<double, int> candidate{s, x};
            if (candidate < candidates[0]) {
              candidates[1] = candidates[0];
              candidates[0] = candidate;
            } else if (candidate < candidates[1]) {
              candidates[1] = candidate;
            }
          }
        for (const auto& candidate : candidates) {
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
          if (r != f.home)
            s += 1LL * z.zout * Un * max(1LL, min<ll>(INF, dis[r][f.home]));
          // Smooth alarms are a risk signal; do not ban busy but healthy
          // machines.
          s += min(3., alarmScore[x] / 100.) * z.c * minprice * dt * .15;
          if (s < best) {
            best = s;
            bx = x;
            chosenCost = cost;
            chosenDt = dt;
          }
        }
      }
      if (bx < 0) continue;
      double finish =
          now + chosenDt + max(0., z.tl - z.e * tenantRatio[f.o] - 1.);
      double future =
          max(0., f.remcost - z.c * minprice * (z.e * tenantRatio[f.o] + 1.));
      if (revenue(f, finish) < chosenCost + future) continue;
      if (commands >= 19900) return;
      commands++;
      out += "RUN " + to_string(z.id) + " " + to_string(bx) + "\n";
      runjob(j, bx);
      head -= z.c;
    }
  }
}
int main() {
  ios::sync_with_stdio(false);
  cin.tie(nullptr);
  if (!(cin >> T >> D >> N >> R >> M >> K >> L >> I >> P >> W >> E)) return 0;
  cin >> Br >> Ba >> Bn >> Ur >> Un;
  price.resize(D);
  for (int& v : price) cin >> v;
  minprice = *min_element(price.begin(), price.end());
  rd.resize(R);
  rnode.resize(R);
  rackc.resize(R);
  for (int r = 0; r < R; r++) cin >> rd[r] >> rnode[r] >> rackc[r].cap;
  mr.resize(M);
  mc.resize(M);
  mm.resize(M);
  machine.resize(M);
  rackMachines.resize(R);
  for (int x = 0; x < M; x++) {
    cin >> mr[x] >> mc[x] >> mm[x] >> machine[x].cap;
    rackMachines[mr[x]].push_back(x);
  }
  freec = mc;
  freem = mm;
  mup.assign(M, 1);
  dcOnline.assign(D, 1);
  eup.assign(E, 1);
  edges.resize(E);
  adj.resize(N);
  for (int e = 0; e < E; e++) {
    auto& v = edges[e];
    cin >> v.a >> v.b >> v.w;
    adj[v.a].push_back(e);
    adj[v.b].push_back(e);
  }
  par.resize(K);
  quota.resize(K);
  used.assign(K, 0);
  bill.assign(K, 0);
  rate.assign(K, 0);
  anc.resize(K);
  for (int i = 0; i < K; i++) cin >> par[i] >> quota[i];
  for (int i = 0; i < K; i++)
    for (int a = i; a != -1; a = par[a]) anc[i].push_back(a);
  sz.resize(L);
  for (int& v : sz) cin >> v;
  imgs.resize(I);
  for (auto& v : imgs) {
    int k;
    cin >> k;
    v.resize(k);
    for (int& l : v) cin >> l;
  }
  priority_queue<pair<ll, int>, vector<pair<ll, int>>, greater<pair<ll, int>>>
      hq;
  for (int i = 0; i < 9; i++) {
    ll f;
    cin >> f;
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
    cin >> s >> w;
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
  net();
  jobs.reserve(60000);
  flows.reserve(15000);
  ji.reserve(80000);
  for (int tick = 1; tick <= T; tick++) {
    string s;
    int ne, nq;
    if (!(cin >> s >> now >> ne >> nq)) break;
    for (int a = 0; a < K; a++) bill[a] += rate[a];
    int slot = now % (W + 1), expired = (now - W) % (W + 1);
    if (now > W)
      for (int x = 0; x < M; x++) alarmScore[x] -= hist[expired][x];
    fill(hist[slot].begin(), hist[slot].end(), 0);
    bool dirty = false;
    for (int ev = 0; ev < ne; ev++) {
      cin >> s;
      int x;
      if (s == "DONE") {
        cin >> x;
        release(ji.at(x), true);
      } else if (s == "FAIL") {
        cin >> x;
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
        cin >> x;
        mup[x] = 1;
        machine[x].clear();
      } else if (s == "DCDOWN" || s == "DCUP") {
        cin >> x;
        dcOnline[x] = s == "DCUP";
        dirty = true;
      } else if (s == "LDOWN" || s == "LUP") {
        cin >> x;
        eup[x] = s == "LUP";
        dirty = true;
      } else if (s == "QUOTA") {
        int v;
        cin >> x >> v;
        undoQ.push_back({x, quota[x]});
        quota[x] = v;
      } else if (s == "UNDO") {
        cin >> x;
        while (x--) {
          auto a = undoQ.back();
          undoQ.pop_back();
          quota[a.first] = a.second;
        }
      } else if (s == "LOG") {
        int b;
        string h;
        cin >> x >> b >> h;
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
      } else if (s == "WF") {
        Flow f;
        int n;
        cin >> f.id >> f.o >> f.v >> f.dl >> n;
        f.a = now;
        int fi = flows.size();
        wi[f.id] = fi;
        for (int k = 0; k < n; k++) {
          Job z;
          int np;
          cin >> z.id >> z.c >> z.m >> z.e >> z.img >> z.s >> z.zin >> z.zout >>
              np;
          z.w = fi;
          for (int a = 0; a < np; a++) {
            int id;
            cin >> id;
            z.pre.push_back(ji.at(id));
          }
          ji[z.id] = jobs.size();
          f.js.push_back(jobs.size());
          jobs.push_back(move(z));
        }
        flows.push_back(move(f));
      }
    }
    if (dirty) net();
    string out = "ANS";
    for (int a = 0; a < nq; a++) {
      cin >> s;
      int x, y;
      cin >> x;
      ll ans = 0;
      if (s == "BILL")
        ans = bill[x];
      else if (s == "HEAD") {
        ans = LLONG_MAX;
        for (int b : anc[x]) ans = min(ans, (ll)quota[b] - used[b]);
      } else if (s == "ROUTE") {
        cin >> y;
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
    out += '\n';
    schedule(out);
    out += "END\n";
    cout << out << flush;
  }
}
