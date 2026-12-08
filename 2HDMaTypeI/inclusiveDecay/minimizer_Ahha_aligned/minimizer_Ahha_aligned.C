// Find the 2HDM+a (Type I, ALIGNED: sin(beta-alpha) = 1) parameters that maximise the cross section of
//     import model Pseudoscalar_2HDMI-aligned
//     generate g g > h1 h1 xd xd~ [noborn=QCD]
// for a given (mA, ma), in the spirit of minimizer_AHhha_nonAligned_freeTbCba.C.
//
// Physics. At alignment the H h h coupling vanishes (l6 = 0, TH1x2 = 0): the A -> H a -> (h h)(chi chi~) chain of the
// non-aligned minimizer is absent. What remains (MadGraph channels of the process) is the s-channel pseudoscalars
//     g g -> X* -> h h a,  a -> chi chi~,    X = A (h3) and a (h4), coherently,
// with the tree-level X* -> h h a amplitude (all couplings from the UFO, Pseudoscalar2HDMI_couplings.h):
//     h h X a contact term  +  X* -> a h*, h* -> h h  +  X* -> h A*, A* -> h a  +  X* -> h a*, a* -> h a  (t and u)
// The t/u-channel A becomes resonant for sqrt(s) > mA + mh: g g -> A*/a* -> h A, A -> h a (the dominant MadGraph
// channel when mA > mh + ma), and the s-channel A is resonant for mA > 2 mh + ma (A -> h h a, 3-body).
//     sigma = sigmaNorm * BR(a -> chi chi~) * int dm^2 sigma0(m) (m / pi) Gamma~(m),
//     Gamma~(m) = 1/2 * 1/((2 pi)^3 32 m^3) int dt du | sum_X xi_X M_X(s,t,u) / (M_X^2 - m^2 - i M_X Gamma_X) |^2
// sigma0(m) = sigma(g g -> pseudoscalar of mass m) for a Yukawa factor xi = 1 (sigma0_table.h, LO with nn23lo1,
// normalised to the MadGraph sigma(gg -> A) table), xi_A = TH3x3 / tan(beta), xi_a = TH3x4 / tan(beta).
// Box/pentagon diagrams (h attached to the top loop): heavy-top contact terms times a strength factor (--box, 0.75),
// fitted to the MadGraph runs of gg_hhxx_2HDMI: this part is an APPROXIMATION; check optima with MadGraph.
// The H* -> h h term is zero at alignment.
//
// Free parameters (7):  sin(theta) (sinp), tan(beta), lambda_3, lambda_P1, lambda_P2, dM = mA - mH+-, and mH.
// (mH no longer enters the signal chain, but it enters Gamma_A (A -> H a), Delta rho, unitarity and stability.)
// Fixed: sin(beta-alpha) = 1, mchi = 10 GeV, g_chi = 1, mh = 125 GeV. Inputs: mA and ma.
// Constraints (one-sided penalties) as in the non-aligned minimizer: Gamma_H/mH, Gamma_A/mA, perturbativity, tree-level
// unitarity, bounded-from-below potential, |Delta rho|, mH+- >= mHcMin.
//
// compile:  g++ -O2 -std=c++17 minimizer_Ahha_aligned.C -o minimize_Ahha_aligned `root-config --cflags --libs`
// run:      ./minimize_Ahha_aligned mA ma [options]     (without arguments: list of options)
#include "Math/Minimizer.h"
#include "Math/Functor.h"
#ifdef MINUIT2_STANDALONE
#include "Minuit2/Minuit2Minimizer.h"
#else
#include "Math/Factory.h"
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <complex>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "Pseudoscalar2HDMI_widths.h"
#include "Pseudoscalar2HDMI_couplings.h"
#include "sigma0_table.h"

static inline double sq_(double x) { return x * x; }

// ---------------------------------------------------------------------------------------------------------------
// configuration (all can be changed on the command line)
// ---------------------------------------------------------------------------------------------------------------
static const int NPAR = 7;
static const char* kNames[NPAR] = {"sinp", "tanb", "lam3", "laP1", "laP2", "dM_A_Hc", "mH"};

struct Config {
  double mA = 0, ma = 0, mchi = 10., gchi = 1., mh = 125.;
  // ranges of the free parameters
  double lo[NPAR] = {0.01, 2., 1., 0., 0., -500., 130.};
  double hi[NPAR] = {std::sqrt(2.) / 2., 20., 10., 10., 10., 150., 1000.};
  double fracWH = 0.20, fracWA = 0.20, drhoMax = 1e-3, mHcMin = 150.;
  double lamMax = 4 * M_PI;   // perturbativity: |lambda_1..5| (Z2 basis), |lam3|, |laP1|, |laP2| < lamMax
  double unitMax = 8 * M_PI;  // tree-level unitarity: largest |eigenvalue| of the 2HDM scattering matrix < unitMax
  double sigmaCal = 0.2485;   // MadGraph sigma(gg -> A) table / LO sigma0_table.h (0.2478-0.2507 over 410-800 GeV)
  double sigmaNorm = 1.0;     // overall normalisation of the full process to MadGraph (see README, validation)
  double mMax = 3000.;        // upper limit of the sqrt(s-hat) integral
  int offshell = 1;           // 1: include the off-shell (3-body) widths of the 2-body channels as MadGraph does
  int nGL = 100;              // Gauss-Legendre nodes of the off-shell width integrals
  int nSeg = 6;               // Gauss-Legendre nodes per segment of the Dalitz and sqrt(s-hat) integrals
  double box = 0.75;          // strength of the top-loop box/pentagon terms (1: heavy-top limit); 0.75 fitted to 3 MG runs
  double penalty = 1e5;
  double tolerance = 1e-3;
  int nSample = 300000;
  int nStart = 30;
  int print = 0;
  std::vector<std::string> seedFiles;         // result tables used as extra starting points (--seeds)
  std::vector<std::vector<double>> starts;    // extra starting points {sinp, tanb, lam3, laP1, laP2, mH+-, mH} (--start)
  double seedDmA = 100., seedDma = 60.;       // rows of a result table used: |mA - row| <= seedDmA, |ma - row| <= seedDma
};
static Config gCfg;

// sigma(g g -> pseudoscalar of mass m) [pb] at 13.6 TeV for xi = 1, MadGraph normalisation
double sigma0_gg(double m) {
  int i = 0;
  if (m <= kS0m[0]) i = 0;
  else if (m >= kS0m[kS0n - 1]) i = kS0n - 2;
  else while (kS0m[i + 1] < m) ++i;
  const double t = (m - kS0m[i]) / (kS0m[i + 1] - kS0m[i]);
  return gCfg.sigmaCal * std::exp((1 - t) * std::log(kS0sigma[i]) + t * std::log(kS0sigma[i + 1]));
}

// ---------------------------------------------------------------------------------------------------------------
// Delta rho. Aligned 2HDM+a part as in HAAahah/scripts/rho.C; outside alignment the h/H weights sin^2(beta-alpha),
// cos^2(beta-alpha) and the gauge-boson terms of the 2HDM are added; the CP-odd state of the doublet is shared between
// A (cos^2 theta) and a (sin^2 theta).
// ---------------------------------------------------------------------------------------------------------------
double Fpv(double m1, double m2) {  // F(x, y) = (x + y)/2 - x y / (x - y) ln(x / y), x = m1^2, y = m2^2
  const double x = m1 * m1, y = m2 * m2;
  if (std::fabs(x - y) < 1e-9 * (x + y)) return 0.;
  return 0.5 * (x + y) - x * y / (x - y) * std::log(x / y);
}

double deltaRho(double sinp, double sinbma, double mA, double mH, double mHc, double ma, double vev, double MW, double MZ) {
  const double mh = 125.;
  const double c2t = 1 - sinp * sinp, s2t = sinp * sinp;
  const double s2ba = sinbma * sinbma, c2ba = 1 - s2ba;
  const double odd_Hc = c2t * Fpv(mHc, mA) + s2t * Fpv(mHc, ma);
  const double odd_H = c2t * Fpv(mA, mH) + s2t * Fpv(ma, mH);
  const double odd_h = c2t * Fpv(mA, mh) + s2t * Fpv(ma, mh);
  const double v = odd_Hc + s2ba * (Fpv(mHc, mH) - odd_H) + c2ba * (Fpv(mHc, mh) - odd_h) +
                   3 * c2ba * (Fpv(MZ, mH) - Fpv(MW, mH) - Fpv(MZ, mh) + Fpv(MW, mh));
  return v / (16. * M_PI * M_PI * vev * vev);
}

// ---------------------------------------------------------------------------------------------------------------
// Widths with off-shell daughters (port of scan2hdma.py widths(), offshell=True). Parents in the order a, H, A, so
// that the widths of a and H are known when they appear as unstable daughters. Z and W have fixed widths; h and H+-
// are treated as stable daughters (as in scan2hdma). An open channel is the plain 2-body width; a closed channel with
// an unstable daughter is integrated over a Breit-Wigner mass of that daughter (running width), the other daughter
// on shell, summed over which daughter is off shell: MadGraph's 3-body widths such as H -> a a* -> a chi chi~.
// ---------------------------------------------------------------------------------------------------------------
static std::vector<double> gGLx, gGLw;
void initGaussLegendre(int n) {
  gGLx.assign(n, 0.); gGLw.assign(n, 0.);
  for (int i = 0; i < n; ++i) {
    double x = std::cos(M_PI * (i + 0.75) / (n + 0.5)), dp = 0;
    for (int it = 0; it < 100; ++it) {
      double p0 = 1., p1 = x;
      for (int k = 2; k <= n; ++k) { const double p2 = ((2 * k - 1) * x * p1 - (k - 1) * p0) / k; p0 = p1; p1 = p2; }
      dp = n * (x * p1 - p0) / (x * x - 1);
      const double dx = p1 / dp;
      x -= dx;
      if (std::fabs(dx) < 1e-15) break;
    }
    gGLx[i] = x; gGLw[i] = 2. / ((1 - x * x) * dp * dp);
  }
}

// sqrt(s) nodes and weights for an off-shell daughter (mass m, width g) between its decay threshold thr and mmax
void bwNodes(double m, double g, double mmax, double thr, bool vec, std::vector<double>& xs, std::vector<double>& ws) {
  xs.clear(); ws.clear();
  const double lo = sq_(std::max(thr, 1e-3)), hi = mmax * mmax;
  if (mmax <= std::max(thr, 1e-3) || hi <= lo) return;
  const double t1 = std::atan((lo - m * m) / (m * g)), t2 = std::atan((hi - m * m) / (m * g));
  auto beta = [thr](double q2) { return std::sqrt(std::max(1. - thr * thr / q2, 0.)); };
  const double b0 = beta(m * m);
  for (size_t i = 0; i < gGLx.size(); ++i) {
    const double t = 0.5 * (t2 - t1) * gGLx[i] + 0.5 * (t1 + t2);
    const double w = 0.5 * (t2 - t1) * gGLw[i] / M_PI;
    const double s = std::min(std::max(m * m + m * g * std::tan(t), lo), hi);
    const double r = vec ? s / (m * m) : s / (m * m) * (b0 > 0 ? beta(s) / b0 : 1.);
    xs.push_back(std::sqrt(s)); ws.push_back(w * r);
  }
}

struct Widths {
  std::map<std::pair<int, int>, double> pw;
  double tot = 0;
  double get(int a, int b) const { auto it = pw.find({std::min(a, b), std::max(a, b)}); return it == pw.end() ? 0. : it->second; }
};

// gam: widths of the possible unstable daughters (filled as the parents are computed), thr: their decay thresholds
template <class PW>
Widths partialWidths(int pdg, double mPar, const std::vector<p2hdm::Chan>& chans, PW pw,
                     std::map<int, double>& gam, std::map<int, double>& thr) {
  Widths W;
  std::vector<double> xs, ws;
  for (size_t k = 0; k < chans.size(); ++k) {
    const auto& c = chans[k];
    const int ids[2] = {c.id1, c.id2};
    const double ms[2] = {c.m1, c.m2};
    double gs[2];
    bool unstable[2];
    for (int i = 0; i < 2; ++i) {
      auto it = gam.find(ids[i]);
      gs[i] = (gCfg.offshell && it != gam.end()) ? it->second : 0.;
      unstable[i] = gs[i] > 1e-3 * std::max(ms[i], 1e-9);
    }
    double w = 0;
    if (ms[0] + ms[1] < mPar) {
      w = pw((int)k, ms[0], ms[1]);
      if (!std::isfinite(w)) w = 0;
    } else if (gCfg.offshell && (unstable[0] || unstable[1])) {
      for (int i = 0; i < 2; ++i) {
        if (!unstable[i]) continue;
        const int j = 1 - i;
        const bool vec = ids[i] == 23 || ids[i] == 24;
        auto ti = thr.find(ids[i]);
        bwNodes(ms[i], gs[i], mPar - ms[j], ti == thr.end() ? 0. : ti->second, vec, xs, ws);
        for (size_t n = 0; n < xs.size(); ++n) {
          const double v = i == 0 ? pw((int)k, xs[n], ms[j]) : pw((int)k, ms[j], xs[n]);
          if (std::isfinite(v)) w += v * ws[n];
        }
      }
    } else continue;
    if (w > 0) { W.pw[{std::min(ids[0], ids[1]), std::max(ids[0], ids[1])}] += w; W.tot += w; }
  }
  gam[pdg] = W.tot;
  if (W.tot > 0) {  // threshold of the dominant channel(s): used for the running width when this particle is off shell
    double t = 1e30;
    for (const auto& c : chans) {
      auto it = W.pw.find({std::min(c.id1, c.id2), std::max(c.id1, c.id2)});
      if (it != W.pw.end() && it->second > 0.05 * W.tot) t = std::min(t, c.m1 + c.m2);
    }
    thr[pdg] = t;
  }
  return W;
}

// ---------------------------------------------------------------------------------------------------------------
// Quartic couplings in the Z2 basis, perturbativity, tree-level unitarity, bounded-from-below potential
// (port of scan_opt.py: z2_basis, unitarity_max, quartic_min). The UFO gives the Higgs-basis couplings l1..l7 with
//   V4 = l1 a^2 + l2 b^2 + l3 a b + l4 |c|^2 + 2 Re[l5 c^2 + l6 a c + l7 b c],  a = |H1|^2, b = |H2|^2, c = H1^+ H2;
// rotating by beta to the Z2 basis (Phi1, Phi2) and fitting
//   V4 = lam1/2 A^2 + lam2/2 B^2 + lam3 A B + lam4 |C|^2 + lam5 Re C^2 + lam6 A Re C + lam7 B Re C
// on fixed random field configurations (exact: V4 is a quadratic form in these invariants).
// ---------------------------------------------------------------------------------------------------------------
typedef std::complex<double> cd;
struct Doublets { cd h1[2], h2[2]; };
static std::vector<Doublets> gZ2conf;           // configurations for the fit
static std::vector<std::vector<double>> gZ2pinv;  // 7 x N pseudo-inverse of the design matrix
static std::vector<Doublets> gDirs;             // random directions for the bounded-from-below test (fallback)

static double V4(const double* l, double a, double b, cd c) {
  return l[0] * a * a + l[1] * b * b + l[2] * a * b + l[3] * std::norm(c) +
         2 * std::real(l[4] * c * c + l[5] * a * c + l[6] * b * c);
}
static void invariants(const cd* x, const cd* y, double& a, double& b, cd& c) {
  a = std::norm(x[0]) + std::norm(x[1]); b = std::norm(y[0]) + std::norm(y[1]);
  c = std::conj(x[0]) * y[0] + std::conj(x[1]) * y[1];
}

void initZ2() {
  std::mt19937 rng(7);
  std::normal_distribution<double> nd(0., 1.);
  auto draw = [&]() { Doublets d; for (int k = 0; k < 2; ++k) { d.h1[k] = cd(nd(rng), nd(rng)); d.h2[k] = cd(nd(rng), nd(rng)); } return d; };
  const int N = 60;
  std::vector<std::vector<double>> X;
  for (int n = 0; n < N; ++n) {
    gZ2conf.push_back(draw());
    double A, B; cd C;
    invariants(gZ2conf.back().h1, gZ2conf.back().h2, A, B, C);
    X.push_back({A * A / 2, B * B / 2, A * B, std::norm(C), std::real(C * C), A * std::real(C), B * std::real(C)});
  }
  // (X^T X)^-1 X^T by Gauss-Jordan
  double M[7][14] = {{0}};
  for (int i = 0; i < 7; ++i) {
    for (int j = 0; j < 7; ++j) for (int n = 0; n < N; ++n) M[i][j] += X[n][i] * X[n][j];
    M[i][7 + i] = 1;
  }
  for (int c = 0; c < 7; ++c) {
    int piv = c;
    for (int r = c + 1; r < 7; ++r) if (std::fabs(M[r][c]) > std::fabs(M[piv][c])) piv = r;
    for (int k = 0; k < 14; ++k) std::swap(M[c][k], M[piv][k]);
    const double d = M[c][c];
    for (int k = 0; k < 14; ++k) M[c][k] /= d;
    for (int r = 0; r < 7; ++r) if (r != c) { const double f = M[r][c]; for (int k = 0; k < 14; ++k) M[r][k] -= f * M[c][k]; }
  }
  gZ2pinv.assign(7, std::vector<double>(N, 0.));
  for (int i = 0; i < 7; ++i) for (int n = 0; n < N; ++n) for (int j = 0; j < 7; ++j) gZ2pinv[i][n] += M[i][7 + j] * X[n][j];
  for (int n = 0; n < 4000; ++n) gDirs.push_back(draw());
}

// Higgs-basis l[0..6] -> Z2-basis lam[0..6] (lam1..lam7)
void z2Basis(const double* l, double tb, double* lam) {
  const double be = std::atan(tb), cb = std::cos(be), sb = std::sin(be);
  for (int i = 0; i < 7; ++i) lam[i] = 0;
  for (size_t n = 0; n < gZ2conf.size(); ++n) {
    const auto& P = gZ2conf[n];
    cd x[2], y[2];
    for (int k = 0; k < 2; ++k) { x[k] = cb * P.h1[k] + sb * P.h2[k]; y[k] = -sb * P.h1[k] + cb * P.h2[k]; }
    double a, b; cd c;
    invariants(x, y, a, b, c);
    const double v = V4(l, a, b, c);
    for (int i = 0; i < 7; ++i) lam[i] += gZ2pinv[i][n] * v;
  }
}

// largest |eigenvalue| of the tree-level 2 -> 2 scattering matrix (Z2 basis, lam1/2 normalisation; scan_opt.py)
double unitarityMax(const double* lam) {
  const double l1 = lam[0], l2 = lam[1], l3 = lam[2], l4 = lam[3], l5 = lam[4];
  auto r = [](double x) { return std::sqrt(std::max(x, 0.)); };
  double ev[12];
  int k = 0;
  for (int s : {1, -1}) {
    ev[k++] = 1.5 * (l1 + l2) + s * r(2.25 * sq_(l1 - l2) + sq_(2 * l3 + l4));
    ev[k++] = 0.5 * (l1 + l2) + s * 0.5 * r(sq_(l1 - l2) + 4 * l4 * l4);
    ev[k++] = 0.5 * (l1 + l2) + s * 0.5 * r(sq_(l1 - l2) + 4 * l5 * l5);
  }
  ev[k++] = l3 + 2 * l4 - 3 * l5; ev[k++] = l3 - l5; ev[k++] = l3 + 2 * l4 + 3 * l5;
  ev[k++] = l3 + l5; ev[k++] = l3 + l4; ev[k++] = l3 - l4;
  double m = 0;
  for (double e : ev) m = std::max(m, std::fabs(e));
  return m;
}

// bounded-from-below margin (> 0: bounded). Z2-symmetric quartics (lam6 = lam7 = 0): the exact conditions
// lam1 > 0, lam2 > 0, lam3 > -sqrt(lam1 lam2), lam3 + lam4 - |lam5| > -sqrt(lam1 lam2); otherwise the minimum of
// V4 / (a + b)^2 over random directions (as scan_opt.quartic_min)
double boundedMargin(const double* l, const double* lam) {
  if (std::fabs(lam[5]) + std::fabs(lam[6]) < 1e-6 * (1 + std::fabs(lam[0]) + std::fabs(lam[1]))) {
    if (lam[0] <= 0 || lam[1] <= 0) return std::min(lam[0], lam[1]);
    const double r = std::sqrt(lam[0] * lam[1]);
    return std::min({lam[0], lam[1], lam[2] + r, lam[2] + lam[3] - std::fabs(lam[4]) + r});
  }
  double q = 1e30;
  for (const auto& d : gDirs) {
    double a, b; cd c;
    invariants(d.h1, d.h2, a, b, c);
    q = std::min(q, V4(l, a, b, c) / sq_(a + b));
  }
  return q;
}

// ---------------------------------------------------------------------------------------------------------------
// Kinematics of X*(m) -> h(1) h(2) a(3).  t = m13^2, u = m23^2, s = m12^2 = m^2 + 2 mh^2 + ma^2 - t - u.
// The amplitude is  sum_k C_k f_k(s, t, u)  with the basis
//     f0 = 1,  f1 = P_h(s),  f2 = P_A(t) + P_A(u),  f3 = P_a(t) + P_a(u),   P_Y(q^2) = 1 / (m_Y^2 - q^2 - i m_Y G_Y),
// so int dt du |M|^2 = sum_kl C_k C_l^* I_kl(m, Gamma_A). The I_kl depend only on mA, ma (fixed for a run), on m and on
// Gamma_A (the t/u-channel A is resonant inside the Dalitz plot for m > mA + mh). They are tabulated once per run on a
// grid of m and ln Gamma_A and interpolated. h and a in the t/u and s channels never come on shell (s >= 4 mh^2,
// t >= (mh + ma)^2), so their widths are irrelevant and set to 0.
// ---------------------------------------------------------------------------------------------------------------
static const int NB = 4;
typedef std::array<cd, NB * NB> Imat;

static std::vector<double> gSegX, gSegW;  // Gauss-Legendre nodes on [-1, 1] for one segment
void initSegmentNodes(int n) {
  const auto x0 = gGLx, w0 = gGLw;
  initGaussLegendre(n);
  gSegX = gGLx; gSegW = gGLw;
  gGLx = x0; gGLw = w0;
}

// nodes on [lo, hi], with segments graded around a pole at M2 of width MG (= M Gamma) and at extra breakpoints
void buildNodes(double lo, double hi, double M2, double MG, const std::vector<double>& extra, std::vector<double>& x,
                std::vector<double>& w) {
  x.clear(); w.clear();
  if (hi <= lo) return;
  std::vector<double> b = {lo, hi};
  if (MG > 0) {
    b.push_back(M2);
    for (double f = 1; f < 1e12; f *= 4) { b.push_back(M2 - f * MG); b.push_back(M2 + f * MG); }
  }
  for (double e : extra) b.push_back(e);
  std::sort(b.begin(), b.end());
  std::vector<double> c;
  for (double v : b) if (v >= lo && v <= hi && (c.empty() || v - c.back() > 1e-12 * (std::fabs(hi) + 1))) c.push_back(v);
  if (c.back() < hi) c.push_back(hi);
  for (size_t s = 0; s + 1 < c.size(); ++s)
    for (size_t i = 0; i < gSegX.size(); ++i) {
      x.push_back(0.5 * (c[s + 1] - c[s]) * gSegX[i] + 0.5 * (c[s + 1] + c[s]));
      w.push_back(0.5 * (c[s + 1] - c[s]) * gSegW[i]);
    }
}

// I_kl(m, Gamma_A) by direct integration over the Dalitz plot
Imat dalitzIntegrals(double m, double GA) {
  const double mh = gCfg.mh, ma = gCfg.ma, mA = gCfg.mA;
  Imat I; I.fill(cd(0, 0));
  const double tlo = sq_(mh + ma), thi = sq_(m - mh);
  if (m <= 2 * mh + ma || thi <= tlo) return I;
  std::vector<double> tx, tw, ux, uw;
  buildNodes(tlo, thi, mA * mA, mA * GA, {}, tx, tw);
  const cd i(0, 1);
  auto PA = [&](double q2) { return 1. / (mA * mA - q2 - i * mA * GA); };
  for (size_t it = 0; it < tx.size(); ++it) {
    const double t = tx[it], rt = std::sqrt(t);
    const double E3 = (t - mh * mh + ma * ma) / (2 * rt), E2 = (m * m - t - mh * mh) / (2 * rt);
    const double p3 = std::sqrt(std::max(E3 * E3 - ma * ma, 0.)), p2 = std::sqrt(std::max(E2 * E2 - mh * mh, 0.));
    const double ulo = sq_(E2 + E3) - sq_(p2 + p3), uhi = sq_(E2 + E3) - sq_(p2 - p3);
    buildNodes(ulo, uhi, mA * mA, mA * GA, {}, ux, uw);
    for (size_t iu = 0; iu < ux.size(); ++iu) {
      const double u = ux[iu], s = m * m + 2 * mh * mh + ma * ma - t - u, wt = tw[it] * uw[iu];
      const cd f[NB] = {1., 1. / (mh * mh - s), PA(t) + PA(u), 1. / (ma * ma - t) + 1. / (ma * ma - u)};
      for (int k = 0; k < NB; ++k)
        for (int l = k; l < NB; ++l) I[k * NB + l] += wt * f[k] * std::conj(f[l]);
    }
  }
  for (int k = 0; k < NB; ++k) for (int l = 0; l < k; ++l) I[k * NB + l] = std::conj(I[l * NB + k]);
  return I;
}

struct KinTable {
  std::vector<double> m, lnG;
  std::vector<Imat> I;  // index im * nG + ig
  Imat at(double mm, double GA) const {
    Imat r; r.fill(cd(0, 0));
    if (mm <= m.front() || mm >= m.back()) return r;
    const int im = std::upper_bound(m.begin(), m.end(), mm) - m.begin() - 1;
    const double fm = (mm - m[im]) / (m[im + 1] - m[im]);
    const double lg = std::min(std::max(std::log(GA), lnG.front()), lnG.back());
    int ig = std::upper_bound(lnG.begin(), lnG.end(), lg) - lnG.begin() - 1;
    ig = std::min(std::max(ig, 0), (int)lnG.size() - 2);
    const double fg = (lg - lnG[ig]) / (lnG[ig + 1] - lnG[ig]);
    const int nG = lnG.size();
    const Imat& a = I[im * nG + ig], &b = I[im * nG + ig + 1], &c = I[(im + 1) * nG + ig], &d = I[(im + 1) * nG + ig + 1];
    for (int k = 0; k < NB * NB; ++k)
      r[k] = (1 - fm) * ((1 - fg) * a[k] + fg * b[k]) + fm * ((1 - fg) * c[k] + fg * d[k]);
    return r;
  }
};
static KinTable gKin;

void buildKinTable() {
  const double mh = gCfg.mh, mA = gCfg.mA, mmin = 2 * mh + gCfg.ma;
  std::vector<double>& M = gKin.m;
  M.clear();
  for (double x = mmin; x < gCfg.mMax * 1.0001; x *= 1.008) M.push_back(x);
  for (double d : {0.02, 0.1, 0.3, 1., 2., 4., 7.}) M.push_back(mmin + d);
  if (mA + mh > mmin)
    for (double d : {-3., -1., -0.3, -0.1, 0., 0.05, 0.15, 0.3, 0.6, 1., 1.5, 2.2, 3., 4.5, 6., 8.}) M.push_back(mA + mh + d);
  std::sort(M.begin(), M.end());
  M.erase(std::remove_if(M.begin(), M.end(), [&](double x) { return x < mmin; }), M.end());
  M.erase(std::unique(M.begin(), M.end(), [](double a, double b) { return std::fabs(a - b) < 1e-6; }), M.end());
  gKin.lnG.clear();
  for (int j = 0; j < 80; ++j) gKin.lnG.push_back(std::log(1e-6 * mA) + j * std::log(0.5 / 1e-6) / 79.);
  gKin.I.assign(M.size() * gKin.lnG.size(), Imat{});
  for (size_t im = 0; im < M.size(); ++im)
    for (size_t ig = 0; ig < gKin.lnG.size(); ++ig) gKin.I[im * gKin.lnG.size() + ig] = dalitzIntegrals(M[im], std::exp(gKin.lnG[ig]));
}

// ---------------------------------------------------------------------------------------------------------------
// model evaluation
// ---------------------------------------------------------------------------------------------------------------
struct Point {
  double par[NPAR];
  double mH, mHc, xsec, sigmaHHa, brAha, brachichi, gA, gH, ga, gA3, maxLam, drho;
  double xiA, xia, unit, bounded, lamZ2[7];
};

// coefficients alpha_{X,k} of the X* -> h h a amplitude, X = A (0), a (1)
void amplitudeCoefficients(const p2hdm::Model& m, double alpha[2][NB]) {
  const double hhh = p2hdm::c_hhh(m), hAa = p2hdm::c_hAa(m), hAA = p2hdm::c_hAA(m), haa = p2hdm::c_haa(m);
  const double A[NB] = {p2hdm::c_hhAa(m), hhh * hAa, hAA * hAa, hAa * haa};
  const double a[NB] = {p2hdm::c_hhaa(m), hhh * haa, hAa * hAa, haa * haa};
  for (int k = 0; k < NB; ++k) { alpha[0][k] = A[k]; alpha[1][k] = a[k]; }
}

double quadForm(const cd* C, const Imat& I) {
  cd s = 0;
  for (int k = 0; k < NB; ++k) for (int l = 0; l < NB; ++l) s += C[k] * std::conj(C[l]) * I[k * NB + l];
  return s.real();
}

// sigma(g g -> h h a) [pb]: int dm^2 sigma0(m) (m / pi) Gamma~(m); exact = 1: Dalitz integrals computed directly (check)
// Box/pentagon diagrams (h attached to the top loop) in the heavy-top limit, normalised to the exact triangle:
// L_eff ~ G Gtilde arg(m_t(h, A, a)), arg = arctan(Y / (1 + h/v)), Y = (xi_A A + xi_a a) / v, gives, relative to the
// g g X vertex xi_X: g g -> h Y contact  -xi_Y / v  and  g g -> h h a contact  +2 xi_a / v^2.
// contact[k] adds to the amplitude coefficient C_k (not multiplied by an s-channel propagator).
void boxCoefficients(const p2hdm::Model& m, double xiA, double xia, double contact[NB]) {
  const double v = m.vev, b = gCfg.box;
  contact[0] = b * 2 * xia / (v * v);
  contact[1] = 0;
  contact[2] = -b * xiA * p2hdm::c_hAa(m) / v;
  contact[3] = -b * xia * p2hdm::c_haa(m) / v;
}

double sigmaHHa(const double alpha[2][NB], const double contact[NB], double xiA, double xia, double GA, double Ga,
                bool exact = false) {
  const double mA = gCfg.mA, ma = gCfg.ma, mh = gCfg.mh, mmin = 2 * mh + ma, lo = mmin * mmin, hi = sq_(gCfg.mMax);
  std::vector<double> extra;
  for (double x = mmin * 1.1; x < gCfg.mMax; x *= 1.1) extra.push_back(x * x);
  if (mA + mh > mmin) for (double d : {0., 1., 5., 20.}) extra.push_back(sq_(mA + mh + d));
  std::vector<double> x, w;
  buildNodes(lo, hi, mA * mA, mA * GA, extra, x, w);
  const cd i(0, 1);
  double sig = 0;
  for (size_t n = 0; n < x.size(); ++n) {
    const double m2 = x[n], m = std::sqrt(m2);
    const cd DA = xiA / (mA * mA - m2 - i * mA * GA), Da = xia / (ma * ma - m2 - i * ma * Ga);
    cd C[NB];
    for (int k = 0; k < NB; ++k) C[k] = DA * alpha[0][k] + Da * alpha[1][k] + contact[k];
    const Imat I = exact ? dalitzIntegrals(m, GA) : gKin.at(m, GA);
    const double gam = 0.5 / (std::pow(2 * M_PI, 3) * 32. * m2 * m) * quadForm(C, I);
    sig += w[n] * sigma0_gg(m) * m / M_PI * gam;
  }
  return sig;
}

Point evaluate(const double* x) {
  Point p{};
  for (int i = 0; i < NPAR; ++i) p.par[i] = x[i];
  const double sinp = x[0], tb = x[1], lam3 = x[2], laP1 = x[3], laP2 = x[4];
  p.mHc = gCfg.mA - x[5];
  p.mH = x[6];
  p2hdm::Model m;
  m.mh1 = gCfg.mh; m.mh2 = p.mH; m.mh3 = gCfg.mA; m.mhc = p.mHc; m.mh4 = gCfg.ma; m.MXd = gCfg.mchi; m.gPXd = gCfg.gchi;
  m.sinp = sinp; m.sinbma = 1.; m.tanbeta = tb; m.lam3 = lam3; m.laP1 = laP1; m.laP2 = laP2;
  m.compute();
  std::map<int, double> gam = {{23, m.WZ}, {24, m.WW}}, thr = {{23, 0.}, {24, 0.}};
  const Widths wa = partialWidths(55, m.mh4, m.chans_a(), [&m](int k, double x, double y) { return m.pw_a(k, x, y); }, gam, thr);
  const Widths wH = partialWidths(35, m.mh2, m.chans_H(), [&m](int k, double x, double y) { return m.pw_H(k, x, y); }, gam, thr);
  const Widths wA = partialWidths(36, m.mh3, m.chans_A(), [&m](int k, double x, double y) { return m.pw_A(k, x, y); }, gam, thr);
  double alpha[2][NB];
  amplitudeCoefficients(m, alpha);
  p.ga = wa.tot; p.gH = wH.tot;
  // 3-body A -> h h a (open for mA > 2 mh + ma), added to Gamma_A
  p.gA3 = 0;
  if (gCfg.mA > 2 * gCfg.mh + gCfg.ma) {
    cd C[NB];
    for (int k = 0; k < NB; ++k) C[k] = alpha[0][k];
    p.gA3 = 0.5 / (std::pow(2 * M_PI, 3) * 32. * std::pow(gCfg.mA, 3)) * quadForm(C, gKin.at(gCfg.mA, std::max(wA.tot, 1e-9)));
  }
  p.gA = wA.tot + p.gA3;
  p.brAha = p.gA > 0 ? wA.get(25, 55) / p.gA : 0;
  p.brachichi = p.ga > 0 ? wa.get(52, 52) / p.ga : 0;
  p.xiA = m.TH3x3 / tb; p.xia = m.TH3x4 / tb;
  double contact[NB];
  boxCoefficients(m, p.xiA, p.xia, contact);
  p.sigmaHHa = gCfg.sigmaNorm * sigmaHHa(alpha, contact, p.xiA, p.xia, p.gA, p.ga);
  p.xsec = p.sigmaHHa * p.brachichi;
  const double lH[7] = {m.l1, m.l2, m.l3, m.l4, m.l5, m.l6, m.l7};
  z2Basis(lH, tb, p.lamZ2);
  p.maxLam = std::max({std::fabs(lam3), std::fabs(laP1), std::fabs(laP2)});
  for (int i = 0; i < 5; ++i) p.maxLam = std::max(p.maxLam, std::fabs(p.lamZ2[i]));
  p.unit = unitarityMax(p.lamZ2);
  p.bounded = boundedMargin(lH, p.lamZ2);
  p.drho = deltaRho(sinp, 1., gCfg.mA, p.mH, p.mHc, gCfg.ma, m.vev, m.MW, m.MZ);
  return p;
}

// relative violations of the constraints (0 when satisfied)
std::vector<double> violations(const Point& p) {
  auto over = [](double x, double lim) { return x > lim ? (x - lim) / lim : 0.; };
  return {over(p.gH / p.mH, gCfg.fracWH), over(p.gA / gCfg.mA, gCfg.fracWA), over(p.maxLam, gCfg.lamMax),
          over(p.unit, gCfg.unitMax), p.bounded < 0 ? -p.bounded : 0., over(std::fabs(p.drho), gCfg.drhoMax),
          over(gCfg.mHcMin, p.mHc)};
}
static const char* kConstraintNames[] = {"Gamma_H/mH", "Gamma_A/mA", "perturbativity max|lambda|", "unitarity",
                                         "bounded from below", "|Delta rho|", "mH+- >= mHcMin"};

double penalties(const Point& p) {
  double s = 0;
  for (double v : violations(p)) s += v * v;
  return gCfg.penalty * s;
}

bool allowed(const Point& p) {
  for (double v : violations(p)) if (v > gCfg.tolerance) return false;
  return true;
}

double functionForMinimize(const double* par) {
  const Point p = evaluate(par);
  return (p.xsec > 0 ? -std::log(p.xsec) : 1e3) + penalties(p);
}

// ---------------------------------------------------------------------------------------------------------------
ROOT::Math::Minimizer* makeMinimizer() {
#ifdef MINUIT2_STANDALONE
  return new ROOT::Minuit2::Minuit2Minimizer(ROOT::Minuit2::kMigrad);
#else
  return ROOT::Math::Factory::CreateMinimizer("Minuit2", "Migrad");
#endif
}

void printPoint(const Point& p, const double* err) {
  const bool ok = allowed(p);
  const auto viol = violations(p);
  std::cout << "\n=== Results (mA = " << gCfg.mA << ", ma = " << gCfg.ma << ", aligned) ===" << std::endl;
  std::cout << "Effective cross section sigma(gg -> h h chi chi~) [pb]: " << p.xsec << std::endl;
  if (!ok) {
    std::cout << "CONSTRAINTS VIOLATED (relative violations):";
    for (size_t i = 0; i < viol.size(); ++i) if (viol[i] > 0) std::cout << " " << kConstraintNames[i] << " " << viol[i];
    std::cout << std::endl;
  }
  std::cout << "sigma(gg -> h h a) [pb] = " << p.sigmaHHa << ", BR(a->chichi) = " << p.brachichi
            << ", BR(A->h a) = " << p.brAha << ", xi_A = " << p.xiA << ", xi_a = " << p.xia << std::endl;
  std::cout << "Gamma_A = " << p.gA << " (3-body A->hha " << p.gA3 << "), Gamma_a = " << p.ga << ", Gamma_H = " << p.gH
            << " GeV" << std::endl;
  std::cout << "Gamma_A/mA = " << p.gA / gCfg.mA << ", Gamma_H/mH = " << p.gH / p.mH << ", max|lambda_i| = " << p.maxLam
            << ", unitarity max|e| / 8pi = " << p.unit / (8 * M_PI) << ", bounded-from-below margin = " << p.bounded
            << ", Delta rho = " << p.drho << ", mH+- = " << p.mHc << std::endl;
  std::cout << "Z2-basis quartics lambda_1..5 = " << p.lamZ2[0] << " " << p.lamZ2[1] << " " << p.lamZ2[2] << " "
            << p.lamZ2[3] << " " << p.lamZ2[4] << std::endl;
  for (int v = 0; v < NPAR; ++v) {
    const double lo = gCfg.lo[v], hi = gCfg.hi[v];
    const bool atLimit = std::fabs(p.par[v] - lo) < 1e-3 * (hi - lo) || std::fabs(p.par[v] - hi) < 1e-3 * (hi - lo);
    std::cout << kNames[v] << " = " << p.par[v];
    if (err) std::cout << " +/- " << err[v] << (atLimit ? "   (at the limit of its range)" : "");
    std::cout << std::endl;
  }
  // one line for the scan script
  printf("RESULT %g %g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %.6g %d %.6g %.6g\n",
         gCfg.mA, gCfg.ma, p.mH, p.mHc, p.par[0], p.par[1], p.par[2], p.par[3], p.par[4], p.xsec, p.sigmaHHa, p.brAha,
         p.brachichi, p.gA / gCfg.mA, p.gH / p.mH, p.drho, p.maxLam, p.gA3, ok ? 1 : 0, p.unit / (8 * M_PI), p.bounded);
}

// Warm starts: the points given with --start and the best points of this and neighbouring mass points from result
// tables (--seeds; columns mA ma mH mHc sinp tanb lam3 laP1 laP2 ..., as written by the scan scripts). Narrow optima
// that the random sampling rarely hits are found this way. For a neighbouring mA both the same mH, mH+- and the ones
// shifted by the difference in mA are tried.
std::vector<std::vector<double>> warmStarts(const double* lo, const double* hi) {
  std::vector<std::vector<double>> out;
  auto add = [&](double sinp, double tb, double l3, double l1, double l2, double mHc, double mH) {
    std::vector<double> x = {sinp, tb, l3, l1, l2, gCfg.mA - mHc, mH};
    for (int i = 0; i < NPAR; ++i) x[i] = std::min(std::max(x[i], lo[i]), hi[i]);
    out.push_back(x);
  };
  for (const auto& p : gCfg.starts) add(p[0], p[1], p[2], p[3], p[4], p[5], p[6]);
  for (const auto& file : gCfg.seedFiles) {
    std::ifstream in(file);
    if (!in) { std::cerr << "WARNING: cannot read seed file " << file << std::endl; continue; }
    std::string line;
    while (std::getline(in, line)) {
      if (line.empty() || line[0] == '#') continue;
      std::istringstream is(line);
      double mA, ma, mH, mHc, sinp, tb, l3, l1, l2;
      if (!(is >> mA >> ma >> mH >> mHc >> sinp >> tb >> l3 >> l1 >> l2)) continue;
      if (std::fabs(mA - gCfg.mA) > gCfg.seedDmA || std::fabs(ma - gCfg.ma) > gCfg.seedDma) continue;
      add(sinp, tb, l3, l1, l2, mHc, mH);
      const double d = gCfg.mA - mA;
      if (d != 0) add(sinp, tb, l3, l1, l2, mHc + d, mH + d);
    }
  }
  return out;
}

void minimize_7d() {
  double lo[NPAR], hi[NPAR];
  for (int i = 0; i < NPAR; ++i) { lo[i] = gCfg.lo[i]; hi[i] = gCfg.hi[i]; }
  hi[5] = std::min(hi[5], gCfg.mA - gCfg.mHcMin);  // mH+- >= mHcMin
  if (hi[5] <= lo[5]) { std::cerr << "empty range for mA - mH+-" << std::endl; return; }

  // 1) random sampling of the 7D box
  std::mt19937 rng(12345);
  std::uniform_real_distribution<double> u(0., 1.);
  std::vector<std::pair<double, std::vector<double>>> samples;
  samples.reserve(gCfg.nSample);
  for (int s = 0; s < gCfg.nSample; ++s) {
    std::vector<double> x(NPAR);
    for (int i = 0; i < NPAR; ++i) x[i] = lo[i] + (hi[i] - lo[i]) * u(rng);
    samples.emplace_back(functionForMinimize(x.data()), x);
  }
  std::sort(samples.begin(), samples.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

  // 2) Migrad from the best samples
  double bestF = 1e300, bestErr[NPAR] = {0};
  std::vector<double> best = samples[0].second;
  ROOT::Math::Functor f(&functionForMinimize, NPAR);
  std::vector<std::vector<double>> starts = warmStarts(lo, hi);
  const size_t nWarm = starts.size();
  for (int s = 0; s < gCfg.nStart && s < (int)samples.size(); ++s) starts.push_back(samples[s].second);
  std::cerr << "Migrad starts: " << nWarm << " warm + " << starts.size() - nWarm << " from random sampling" << std::endl;
  for (size_t s = 0; s < starts.size(); ++s) {
    std::vector<double> from = starts[s];
    // a warm start is itself a candidate, so the result is never worse than an allowed seed
    if (s < nWarm && allowed(evaluate(from.data())) && functionForMinimize(from.data()) < bestF) {
      bestF = functionForMinimize(from.data());
      best = from;
      for (int v = 0; v < NPAR; ++v) bestErr[v] = 0;
    }
    for (int restart = 0; restart < 3; ++restart) {  // restart Migrad from its end point (it stalls on the boundaries)
    ROOT::Math::Minimizer* minimizer = makeMinimizer();
    if (!minimizer) { std::cerr << "Error: Could not create minimizer!" << std::endl; return; }
    minimizer->SetMaxFunctionCalls(1000000);
    minimizer->SetTolerance(0.001);
    minimizer->SetPrintLevel(gCfg.print);
    minimizer->SetFunction(f);
    for (int v = 0; v < NPAR; ++v)
      minimizer->SetLimitedVariable(v, kNames[v], from[v], 0.02 * (hi[v] - lo[v]), lo[v], hi[v]);
    minimizer->Minimize();
    if (minimizer->MinValue() < bestF) {
      bestF = minimizer->MinValue();
      best.assign(minimizer->X(), minimizer->X() + NPAR);
      for (int v = 0; v < NPAR; ++v) bestErr[v] = minimizer->Errors()[v];
    }
    from.assign(minimizer->X(), minimizer->X() + NPAR);
    delete minimizer;
    }
  }
  const Point p = evaluate(best.data());
  if (!allowed(p)) std::cout << "\nNO ALLOWED POINT FOUND; the least-violating point is shown." << std::endl;
  printPoint(p, bestErr);
}

void usage() {
  std::cout << "Usage: ./minimize_Ahha_aligned mA ma [options]\n"
               "  ranges of the free parameters (lo hi):\n"
               "    --sinp 0.01 0.7071  --tb 2 20  --lam3 1 10  --laP1 0 10  --laP2 0 10  --dM -500 150  --mH 130 1000\n"
               "    (dM = mA - mH+-; fix a parameter with lo = hi, e.g. --dM 0 0)\n"
               "  constraints: --fracWH 0.05  --fracWA 0.10  --drhoMax 1e-3  --mHcMin 150  --lamMax 12.566  --unitMax 25.133\n"
               "  other: --mchi 10  --gchi 1  --sigmaNorm 1  --sigmaCal 0.2485  --mMax 3000  --nSeg 6  --box 0.75  --offshell 1  --nGL 100\n"
               "         --nSample 300000  --nStart 30  --print 0\n"
               "  warm starts: --seeds FILE (result table; repeatable; rows with |dmA| <= --seedDmA 100, |dma| <= --seedDma 60)\n"
               "               --start sinp tb lam3 laP1 laP2 mHc mH (repeatable)\n"
               "  --eval sinp tb lam3 laP1 laP2 mHc mH : evaluate one point (no minimisation), with a check of the\n"
               "         tabulated Dalitz integrals against a direct integration\n";
}

int main(int argc, char* argv[]) {
  if (argc < 3) { usage(); return 1; }
  gCfg.mA = std::atof(argv[1]);
  gCfg.ma = std::atof(argv[2]);
  const std::vector<std::string> rangeOpt = {"--sinp", "--tb", "--lam3", "--laP1", "--laP2", "--dM", "--mH"};
  bool doEval = false;
  double evalPar[NPAR] = {0};
  for (int i = 3; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() { if (i + 1 >= argc) { std::cerr << "missing value after " << a << std::endl; std::exit(1); } return std::atof(argv[++i]); };
    const auto r = std::find(rangeOpt.begin(), rangeOpt.end(), a);
    if (r != rangeOpt.end()) { const int k = r - rangeOpt.begin(); gCfg.lo[k] = next(); gCfg.hi[k] = next(); }
    else if (a == "--seeds") { if (i + 1 >= argc) { std::cerr << "missing file after --seeds" << std::endl; return 1; } gCfg.seedFiles.push_back(argv[++i]); }
    else if (a == "--start") { std::vector<double> p(NPAR); for (int k = 0; k < NPAR; ++k) p[k] = next(); gCfg.starts.push_back(p); }
    else if (a == "--seedDmA") gCfg.seedDmA = next();
    else if (a == "--seedDma") gCfg.seedDma = next();
    else if (a == "--eval") { doEval = true; for (int k = 0; k < NPAR; ++k) evalPar[k] = next(); }
    else if (a == "--fracWH") gCfg.fracWH = next();
    else if (a == "--fracWA") gCfg.fracWA = next();
    else if (a == "--drhoMax") gCfg.drhoMax = next();
    else if (a == "--mHcMin") gCfg.mHcMin = next();
    else if (a == "--mchi") gCfg.mchi = next();
    else if (a == "--gchi") gCfg.gchi = next();
    else if (a == "--lamMax") gCfg.lamMax = next();
    else if (a == "--unitMax") gCfg.unitMax = next();
    else if (a == "--sigmaNorm") gCfg.sigmaNorm = next();
    else if (a == "--sigmaCal") gCfg.sigmaCal = next();
    else if (a == "--mMax") gCfg.mMax = next();
    else if (a == "--nSeg") gCfg.nSeg = (int)next();
    else if (a == "--box") gCfg.box = next();
    else if (a == "--offshell") gCfg.offshell = (int)next();
    else if (a == "--nGL") gCfg.nGL = (int)next();
    else if (a == "--nSample") gCfg.nSample = (int)next();
    else if (a == "--nStart") gCfg.nStart = (int)next();
    else if (a == "--print") gCfg.print = (int)next();
    else { std::cerr << "unknown option " << a << std::endl; usage(); return 1; }
  }
  for (int k = 0; k < NPAR; ++k)
    if (gCfg.hi[k] - gCfg.lo[k] < 1e-9) gCfg.hi[k] = gCfg.lo[k] + 1e-6 * std::max(1., std::fabs(gCfg.lo[k]));
  initGaussLegendre(gCfg.nGL);
  initSegmentNodes(gCfg.nSeg);
  initZ2();
  const auto t0 = std::chrono::steady_clock::now();
  buildKinTable();
  std::cerr << "kinematic table: " << gKin.m.size() << " x " << gKin.lnG.size() << " points in "
            << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s" << std::endl;
  if (doEval) {
    double x[NPAR];
    for (int k = 0; k < NPAR; ++k) x[k] = evalPar[k];
    x[5] = gCfg.mA - evalPar[5];  // mHc given -> dM
    const Point p = evaluate(x);
    printPoint(p, nullptr);
    // check of the table interpolation against a direct integration of the Dalitz plot at every sqrt(s-hat) node
    p2hdm::Model m;
    m.mh1 = gCfg.mh; m.mh2 = p.mH; m.mh3 = gCfg.mA; m.mhc = p.mHc; m.mh4 = gCfg.ma; m.MXd = gCfg.mchi; m.gPXd = gCfg.gchi;
    m.sinp = x[0]; m.sinbma = 1.; m.tanbeta = x[1]; m.lam3 = x[2]; m.laP1 = x[3]; m.laP2 = x[4];
    m.compute();
    double alpha[2][NB], contact[NB], none[NB] = {0, 0, 0, 0};
    amplitudeCoefficients(m, alpha);
    boxCoefficients(m, p.xiA, p.xia, contact);
    const double direct = gCfg.sigmaNorm * sigmaHHa(alpha, contact, p.xiA, p.xia, p.gA, p.ga, true);
    std::cout << "check: sigma(gg -> h h a) table " << p.sigmaHHa << " pb, direct " << direct << " pb, ratio "
              << p.sigmaHHa / direct << std::endl;
    // A-only and a-only parts (no interference)
    std::cout << "parts: triangles only (no box) " << gCfg.sigmaNorm * sigmaHHa(alpha, none, p.xiA, p.xia, p.gA, p.ga)
              << " pb, A* triangle only " << gCfg.sigmaNorm * sigmaHHa(alpha, none, p.xiA, 0., p.gA, p.ga) << " pb" << std::endl;
    return 0;
  }
  minimize_7d();
  return 0;
}
