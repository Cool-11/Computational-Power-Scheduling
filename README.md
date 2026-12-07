# 星环算力调度系统

交互式算力调度器：每个 tick 先处理平台事件，再回答对账题，最后输出合法调度指令。
评测程序（平台）与我方程序通过标准输入输出交互。提交物是**单文件** `src/main.cpp`（C++17，无第三方依赖）。

## 目录

```
src/main.cpp     提交给 OJ 的单文件调度器（工作流级规划版，当前最优）
src/legacy_greedy.cpp  早期"逐作业贪心"实现，保留作对照
ref/alt79.cpp    外部参考题解（OJ 实测 79/100），本版改造的基线
tools/judge.py   慢速参考实现 + 本地评测器（replay 校验参考实现，run 驱动我方程序）
tools/gen_world.py  随机世界生成器（规模/事件密度可配）
tools/bench.py   批量跑世界，输出对账/合法性/利润表
tools/eval_oj.py 用官方评测程序并行评估多个 seed，直接比利润
tests/samples/   官方样例的完整交互记录（事件 + 对账 + 官方答案）
tests/worlds/    生成的世界
docs/            开发计划、规格表、环境与构建、实验记录、开发日志
```

## 快速开始

```bash
# 编译（Windows 本地用 MSYS2 mingw64 g++；OJ 上直接 g++ -std=c++17 -O2）
g++ -std=c++17 -O2 -o build/solver.exe src/main.cpp

# 1) 用官方样例校验参考实现本身（应输出 100/100 一致）
python tools/judge.py replay tests/samples/sample1.txt
python tools/judge.py replay tests/samples/sample2.txt

# 2) 用官方评测程序跑（最可信；需要 vendor/samples/tpj_win.exe）
python tools/tpj_run.py --params tests/params/oj.in --solver build/solver.exe

# 3) 生成世界并用自建参考评测器交叉验证
python tools/gen_world.py --seed 1 --T 60 --out tests/worlds/w1.in
python tools/judge.py run --world tests/worlds/w1.in --solver build/solver.exe

# 4) 批量回归（0 对账错误 / 0 非法指令 / 总利润）
python tools/bench.py --tag 我的版本 --seeds 1-16 --T 60
```

## 当前状态

| 项目 | 结果 |
|---|---|
| 官方评测程序 `tpj_win.exe`（题面参数，T=500、182 机器、30612 作业） | 对账 0/1767 错、0 非法，**利润 5907466**（上界 17427102，占 33.9%） |
| 官方评测程序另 7 个 seed | 2600322 / 6955861 / 3359975 / 3420635 / 2603602 / 2717678 / 1066444，均 0 错 0 非法 |
| 8 个 seed 合计 | **28631983**（同一份代码，外部参考题解为 25932355，+10.4%） |
| 官方评测程序满规模（T=600、356 机、83026 作业、3567 道对账） | 0 错 0 非法，利润 **9031454**，求解器 **1.17 s / 24 MB** |
| 正式上限规模（T=600、5.7 万作业、3432 道对账） | 0 错 0 非法，**1.17 s**（优化前 1.43 s） |
| 跨参数 23 个世界（D 2~5、T 400~600、load 0.45~1.4、sigma 0.7…） | 平均利润/上界 **29.0%**，0 错 0 非法 |
| 6 个极端参数世界（W=20/60、无前兆、零故障、配额事件 300…） | 全部 0 对账错误、0 非法指令 |
| 留出 seed 66/77（不参与调参） | 2717678 / 1066444，合计较参考题解 **+12.8%** |
| 自建参考实现 vs 官方样例 | 100/100 道对账一致（样例 1+2） |
| 自建随机世界（含 big1/huge/edge） | 对账 0 错、0 非法指令 |

## 调度策略（一句话版）

**工作流级规划 + 限流执行**：

1. **规划**（每个工作流每 24 tick 重算一次）：枚举 6 个候选机架，对每个机架模拟整条链的
   传输时间/费用、逐层镜像拉取（两级 LRU）、以及按依赖顺序的完工时间，取
   「收益 − 成本 − 拥堵惩罚」最大者作为该工作流的 home 机架；
2. **准入**：收益 ≥ 估算成本 × 1.05（每多一个作业再加 5.5%，上限 2.0）；
3. **排序**：`(收益 − 成本) / 工作量^0.9`，乘上截止紧迫度与"已开工"加成；
4. **限流**：每 tick 最多尝试 165 个作业——**这是本轮最大的单点收益**，
   不限流会让低优先级作业先占机器，反而拖累高价值工作流；
5. **选机**：只在 `{home ∪ 输入机架 ∪ 前驱输出机架}` 内找，先按"仓库拉取字节 + 运行费"挑 2 台，
   再精确模拟拉取，最后叠加"延误造成的收益损失"与"占用机会成本"；
6. **止损**：过了 `dl + G` 或超过 `T` 就 `KILL` 全部运行中作业，不再投入。

关键经验：**这份数据里"传输 > 拉取 > 运行"是成本大头**，所以 locality（同一机架）压倒一切；
把作业溢出到别的机架（哪怕只差 1 跳）会让利润掉 40%。

> 两个旋钮：`MARGIN_PCT`（默认 150，官方数据上 150 最优、200 腰斩）与
> `ADMIT_HORIZON`（默认 100 ≈ 不设上限）。都在 `src/main.cpp` 顶部，
> 用 `-D` 覆盖即可做 A/B。

细节见 `docs/规格表.md`、`docs/实验记录.md`、`docs/开发日志.md`。

### 提交变体

策略只有一个旋钮，改编译宏即可（默认 300）：

```bash
# 默认（官方评测器上最优）
g++ -std=c++17 -O2 -o build/solver.exe src/main.cpp
# 更激进（如果正式数据比本地生成器更"便宜"）
g++ -std=c++17 -O2 -DMARGIN_PCT=120 -o build/solver_aggr.exe src/main.cpp
# 更保守（如果利润为负）
g++ -std=c++17 -O2 -DMARGIN_PCT=180 -o build/solver_safe.exe src/main.cpp
```

> **提交物就是 `src/main.cpp` 一个文件**，不需要任何 `-D`；默认值即最优配置
> （`MARGIN_PCT=140`、`ADMIT_HORIZON=100`、`HOME_MODE=3`）。
> 文件顶部已加 `#pragma GCC optimize("O2")` 兜底：OJ 若未加 -O2，满规模耗时从
> 1.43 s 降到 1.28 s（仍偏紧），因此**推荐用 -O2 编译**。

三个版本的对账与指令合法性完全相同（只影响"跑哪些工作流"），
可以安全地用掉几次提交机会做对比。

### 用官方评测程序批量对比

```bash
python tools/eval_oj.py --solver build/solver.exe          # 4 个 seed 并行，输出利润/完成数/上界
python tools/eval_oj.py --solver build/solver_aggr.exe --tag 激进版
```

## 验收顺序

1. 协议正确：持续读写、每轮刷新、第 T 轮后退出。
2. 对账正确：七类对账与参考实现/平台一致。
3. 指令合法：同 tick 内多条指令按顺序执行后仍合法。
4. 利润改进：前三项稳定后再优化策略。
