// SASQUASH audio engine. Header-only C++17, no dependencies, no allocation, no locks, no disk access.
// Internal level convention: 1.0 (0 dBFS) = +26.5 dBu, so the console stage's own clip point is digital full scale.
// Speed: left and right run side by side in one SSE2 register (part of every 64-bit AMD and Intel CPU, so there is no CPU detection and no AVX
// clock drop). Builds with MSVC, clang-cl, clang and GCC. Slow-moving maths runs once per host sample, audio-rate maths at 4x.
#pragma once
#include <stdint.h>
#if defined(__SSE2__) || defined(_M_X64)
  #include <emmintrin.h>
  #define SQ_SSE 1
#elif defined(__wasm_simd128__)
  #include <wasm_simd128.h>
  #define SQ_WSIMD 1
#endif
#if defined(_MSC_VER) && !defined(__clang__)
  #define SQ_INL __forceinline
#else
  #define SQ_INL inline __attribute__((always_inline))
#endif
namespace sq {
// ---------------------------------------------------------------- small maths (freestanding)
static SQ_INL double fab(double x){ return x<0?-x:x; }
static SQ_INL double mn(double a,double b){ return a<b?a:b; }
static SQ_INL double mx(double a,double b){ return a>b?a:b; }
static SQ_INL double clampd(double x,double a,double b){ return x<a?a:x>b?b:x; }
#if SQ_SSE
static SQ_INL double rt(double x){ return _mm_cvtsd_f64(_mm_sqrt_sd(_mm_setzero_pd(),_mm_set_sd(x))); }
#else
static SQ_INL double rt(double x){ return __builtin_sqrt(x); }
#endif
union DB { double d; uint64_t u; };
static SQ_INL double exp2d(double x){   // 1e-7 relative, -138 dB
  if(x<-1000) return 0; if(x>1000) x=1000; int i=(int)(x+1024.5)-1024; double r=(x-i)*0.69314718055994531; DB k; k.u=(uint64_t)((int64_t)i+1023)<<52;
  return k.d*(1+r*(1+r*(.5+r*(1./6+r*(1./24+r*(1./120+r*(1./720)))))));
}
static SQ_INL double log2d(double x){
  if(x<1e-300) x=1e-300; DB k; k.d=x; int e=(int)(k.u>>52)-1023; k.u=(k.u&0xFFFFFFFFFFFFFULL)|0x3FF0000000000000ULL; double m=k.d; if(m>1.41421356237){ m*=.5; e++; }
  double s=(m-1)/(m+1), s2=s*s; return e+2.8853900817779268*s*(1+s2*(1./3+s2*(1./5+s2*(1./7))));
}
static SQ_INL double db2g(double d){ return exp2d(d*0.16609640474436813); }
static SQ_INL double g2db(double g){ return 6.0205999132796239*log2d(g); }
static SQ_INL double expd(double x){ return exp2d(x*1.4426950408889634); }
static inline double flr(double x){ double f=(double)(int64_t)x; return f>x?f-1:f; }
static inline double sind(double x){ x-=6.283185307179586*flr(x/6.283185307179586+.5); double x2=x*x; return x*(1-x2/6*(1-x2/20*(1-x2/42*(1-x2/72*(1-x2/110*(1-x2/156*(1-x2/210*(1-x2/272)))))))); }
static inline double cosd(double x){ return sind(x+1.5707963267948966); }
static inline double tand_(double x){ return sind(x)/cosd(x); }
static inline double onep(double f,double t){ double x=1/(f*t); return x<1e-4?x*(1-.5*x):1-expd(-x); }   // one-pole coefficient, accurate for slow times too
static const double PI=3.14159265358979323846, K20=0.11512925464970229;   // ln(10)/20

// ---------------------------------------------------------------- V: a left/right pair
#if SQ_SSE
struct V { __m128d v; V()=default; SQ_INL V(__m128d q):v(q){} SQ_INL V(double a):v(_mm_set1_pd(a)){} SQ_INL V(double a,double b):v(_mm_set_pd(b,a)){} SQ_INL double a()const{ return _mm_cvtsd_f64(v); } SQ_INL double b()const{ return _mm_cvtsd_f64(_mm_unpackhi_pd(v,v)); } };
static SQ_INL V operator+(V x,V y){ return _mm_add_pd(x.v,y.v); } static SQ_INL V operator-(V x,V y){ return _mm_sub_pd(x.v,y.v); } static SQ_INL V operator*(V x,V y){ return _mm_mul_pd(x.v,y.v); } static SQ_INL V operator/(V x,V y){ return _mm_div_pd(x.v,y.v); }
static SQ_INL V vsqrt(V x){ return _mm_sqrt_pd(x.v); } static SQ_INL V vabs(V x){ return _mm_andnot_pd(_mm_set1_pd(-0.0),x.v); }
static SQ_INL V pick(V c,V x,V y){ __m128d m=_mm_cmpge_pd(c.v,_mm_setzero_pd()); return _mm_or_pd(_mm_and_pd(m,x.v),_mm_andnot_pd(m,y.v)); }   // c>=0 ? x : y
static SQ_INL bool below(V x,double t){ return _mm_movemask_pd(_mm_cmplt_pd(x.v,_mm_set1_pd(t)))==3; }
struct Denorm { unsigned o; Denorm():o(_mm_getcsr()){ _mm_setcsr(o|0x8040); } ~Denorm(){ _mm_setcsr(o); } };   // flush denormals while we run, hand the host its own setting back
#elif SQ_WSIMD
struct V { v128_t v; V()=default; SQ_INL V(v128_t q):v(q){} SQ_INL V(double a):v(wasm_f64x2_splat(a)){} SQ_INL V(double a,double b):v(wasm_f64x2_make(a,b)){} SQ_INL double a()const{ return wasm_f64x2_extract_lane(v,0); } SQ_INL double b()const{ return wasm_f64x2_extract_lane(v,1); } };
static SQ_INL V operator+(V x,V y){ return wasm_f64x2_add(x.v,y.v); } static SQ_INL V operator-(V x,V y){ return wasm_f64x2_sub(x.v,y.v); } static SQ_INL V operator*(V x,V y){ return wasm_f64x2_mul(x.v,y.v); } static SQ_INL V operator/(V x,V y){ return wasm_f64x2_div(x.v,y.v); }
static SQ_INL V vsqrt(V x){ return wasm_f64x2_sqrt(x.v); } static SQ_INL V vabs(V x){ return wasm_f64x2_abs(x.v); }
static SQ_INL V pick(V c,V x,V y){ return wasm_v128_bitselect(x.v,y.v,wasm_f64x2_ge(c.v,wasm_f64x2_splat(0))); }
static SQ_INL bool below(V x,double t){ return wasm_i64x2_all_true(wasm_f64x2_lt(x.v,wasm_f64x2_splat(t))); }
struct Denorm { };
#else
struct V { double x,y; V()=default; SQ_INL V(double a):x(a),y(a){} SQ_INL V(double a,double b):x(a),y(b){} SQ_INL double a()const{ return x; } SQ_INL double b()const{ return y; } };
static SQ_INL V operator+(V p,V q){ return V(p.x+q.x,p.y+q.y); } static SQ_INL V operator-(V p,V q){ return V(p.x-q.x,p.y-q.y); } static SQ_INL V operator*(V p,V q){ return V(p.x*q.x,p.y*q.y); } static SQ_INL V operator/(V p,V q){ return V(p.x/q.x,p.y/q.y); }
static SQ_INL V vsqrt(V p){ return V(rt(p.x),rt(p.y)); } static SQ_INL V vabs(V p){ return V(fab(p.x),fab(p.y)); } static SQ_INL V pick(V c,V p,V q){ return V(c.x>=0?p.x:q.x,c.y>=0?p.y:q.y); } static SQ_INL bool below(V p,double t){ return p.x<t&&p.y<t; }
struct Denorm { };
#endif
static SQ_INL void operator+=(V&x,V y){ x=x+y; }
static SQ_INL double top(V x){ return mx(x.a(),x.b()); }

// ---------------------------------------------------------------- filters, one set of coefficients, both channels at once
struct Biquad { double b0=1,b1=0,b2=0,a1=0,a2=0; V z1=V(0.),z2=V(0.);
  SQ_INL V operator()(V x){ V y=V(b0)*x+z1; z1=V(b1)*x-V(a1)*y+z2; z2=V(b2)*x-V(a2)*y; return y; }
  void clear(){ z1=z2=V(0.); }
  void set(double B0,double B1,double B2,double A0,double A1,double A2){ double q=1/A0; b0=B0*q;b1=B1*q;b2=B2*q;a1=A1*q;a2=A2*q; }
  void lp(double f,double q,double fs){ double w=2*PI*f/fs,c=cosd(w),s=sind(w)/(2*q); set((1-c)/2,1-c,(1-c)/2,1+s,-2*c,1-s); }
  void hp(double f,double q,double fs){ double w=2*PI*f/fs,c=cosd(w),s=sind(w)/(2*q); set((1+c)/2,-(1+c),(1+c)/2,1+s,-2*c,1-s); }
  void bp(double f,double q,double fs){ double w=2*PI*f/fs,c=cosd(w),s=sind(w)/(2*q); set(s,0,-s,1+s,-2*c,1-s); }
  void shelf(double f,double g,bool hi,double fs,double q=.7071){ double A=db2g(g/2),w=2*PI*f/fs,c=cosd(w)*(hi?-1:1),s=sind(w)/(2*q)*2*rt(A),m=hi?-1:1;
    set(A*((A+1)-(A-1)*c+s),m*2*A*((A-1)-(A+1)*c),A*((A+1)-(A-1)*c-s),(A+1)+(A-1)*c+s,-m*2*((A-1)+(A+1)*c),(A+1)+(A-1)*c-s); }
};
struct Lp2 { V b0,b1,a1,a2,z1=V(0.),z2=V(0.);   // low-pass with its own corner per channel (b2 = b0)
  void init(double fa,double fb,double q,double fs){ Biquad p,r; p.lp(fa,q,fs); r.lp(fb,q,fs); b0=V(p.b0,r.b0); b1=V(p.b1,r.b1); a1=V(p.a1,r.a1); a2=V(p.a2,r.a2); z1=z2=V(0.); }
  SQ_INL V operator()(V x){ V u=b0*x,y=u+z1; z1=b1*x-a1*y+z2; z2=u-a2*y; return y; } };
struct Pole { double b0=1,b1=0,a1=0; V z=V(0.); SQ_INL V operator()(V x){ V y=V(b0)*x+z; z=V(b1)*x-V(a1)*y; return y; } void clear(){ z=V(0.); }
  void pz(double fp,double fz,double fs){ double p=tand_(PI*fp/fs),q=tand_(PI*fz/fs); double a0=1+p; b0=(1+q)/a0; b1=(q-1)/a0; a1=(p-1)/a0; } };  // (s+z)/(s+p), HF gain 1

// Half-band resampler, 2x per stage, linear phase. Half its taps are zero and one branch is a plain delay, so only the folded odd taps are computed.
template<int N_> struct Half { enum{N=N_,T=N_+1,M=(N_+1)/2}; double h[M],h0; V up[T*2],da[T*2],db[T*2]; int pu=0,pd=0;
  static double bes(double x){ double s=1,t=1; for(int k=1;k<30;k++){ t*=x*x/(4.*k*k); s+=t; } return s; }
  Half(){ double s=0,g[N+1]; for(int k=0;k<=N;k++){ double x=k,q=x/(N+1),w=bes(7.6*rt(1-q*q))/bes(7.6); g[k]=k==0?.5:(k&1?sind(PI*x/2)/(PI*x)*w:0); s+=(k?2:1)*g[k]; } h0=g[0]/s; for(int i=0;i<M;i++) h[i]=g[N-2*i]/s; clear(); }   // h[i] pairs with history i and N-i
  void clear(){ for(int i=0;i<T*2;i++) up[i]=da[i]=db[i]=V(0.); }
  SQ_INL V fir(const V*c){ V y=V(h[0])*(c[0]+c[N]); for(int i=1;i<M;i++) y+=V(h[i])*(c[i]+c[N-i]); return y; }
  SQ_INL void upsample(V x,V&o0,V&o1){ if(--pu<0) pu=T-1; up[pu]=up[pu+T]=x; const V*c=up+pu; o0=fir(c)*V(2.); o1=c[(N-1)/2]*V(2*h0); }
  SQ_INL V downsample(V a,V b){ if(--pd<0) pd=T-1; da[pd]=da[pd+T]=a; V y=fir(da+pd)+V(h0)*db[pd+1+(N-1)/2]; db[pd]=db[pd+T]=b; return y; } };

// ================================================================ THE DESK: Neve 8028 line path, class-A 1084 channel into 1272 bus amp
// Transformer: flux is the integral of voltage. Magnetising current drawn through the source resistance is what distorts, so iron
// colours the low end first. Rayleigh term (phi*|phi|) = gentle low-level hysteresis thickness, phi^7 = the core running out.
struct Iron { V phi=V(0.),ray; double Li,sat,bias,ib,dt; Lp2 tp; static constexpr double KF=157.0796;   // flux relative to full level at 25 Hz
  void init(double fs,double fc,double rl,double rr,double satf,double offs,double fl,double fr,double q){ dt=1/fs; Li=2*PI*fc; ray=V(rl,rr); sat=satf; bias=offs; phi=V(0.); double s=bias*sat; ib=.6*s*s*s*s*s*s*s; tp.init(fl,fr,q,fs); ibr=ray*V(bias*fab(bias))+V(ib); }
  V ibr;
  SQ_INL V operator()(V v){ V aa=phi*V(KF)+V(bias),ab=vabs(aa),s=aa*V(sat),s2=s*s,s6=s2*s2*s2; V im=V(Li)*phi+ray*aa*ab+V(.6)*s6*s-ibr;
    V e=V(dt)*(V(Li)+V(KF)*(V(2.)*ray*ab+V(4.2*sat)*s6)); V o=v-im; if(below(e,2e-3)) o=o*(V(1.)-e+e*e); else o=o/(V(1.)+e);   // linearised implicit step: stays stable however hard the core is driven
    phi=(phi+o*V(dt))*V(1-.6*dt); return tp(o); } };
// Single-ended class-A stage inside feedback: clean and slightly 2nd-harmonic until the rails, which are not symmetrical.
// Clipping charges the coupling capacitor and slides the operating point, so hard hits leave the stage leaning for ~80 ms.
struct ClassA { V ip,in_,a2,lean=V(0.); double ka,kr,amt;
  void init(double fs,double P0,double P1,double N0,double N1,double A0,double A1,double slide){ ip=V(1/P0,1/P1); in_=V(1/N0,1/N1); a2=V(A0,A1); amt=slide; lean=V(0.); ka=onep(fs,.004); kr=onep(fs,.080); }
  SQ_INL V operator()(V x){ V u=x-lean,r=u*pick(u,ip,in_),y=u; if(!below(vabs(r),.1)){ V r2=r*r,r4=r2*r2; y=u/vsqrt(vsqrt(vsqrt(V(1.)+r4*r4))); }   // below a tenth of the rail the curve is straight to -165 dB
    V tg=V(amt)*(u-y); lean+=(tg-lean)*pick(vabs(tg)-vabs(lean),V(ka),V(kr)); return y+a2*y*y; } };
#ifndef RA1
#define RA1 .0034
#define RA2 .0048
#define CP1 1.72
#define CN1 1.385
#define A21 .00052
#define CP2 1.66
#define CN2 1.345
#define A22 .00042
#endif
struct Desk { Iron i1,o1,i2,o2; ClassA a1,a2; Pole dc;
  void init(double fs,double t,double u){ // t,u: unit-to-unit tolerance, left and right are never identical on a hand-wired desk
    i1.init(fs,2.0,RA1*t,RA1*u,.30,0,74000,74000,.62); a1.init(fs,CP1*t,CP1*u,CN1/t,CN1/u,A21*t,A21*u,.10); o1.init(fs,1.9,RA2,RA2,.42,.018,47500/t,47500/u,.70);
    i2.init(fs,2.0,RA1,RA1,.30,0,74000,74000,.62); a2.init(fs,CP2/t,CP2/u,CN2*t,CN2*u,A22,A22,.10); o2.init(fs,1.9,RA2*t,RA2*u,.42,.018,47500*t,47500*u,.70); dc=Pole(); dc.pz(1.5,0.0001,fs); }
  SQ_INL V operator()(V x,double g1,double g2,double g3){ V y=o1(a1(i1(x*V(g1)))); return dc(o2(a2(i2(y*V(g2))))*V(g3)); } };

// ================================================================ SWAMP: SSL G-series centre section / Bus Compressor 2
// The detector listens after a tracking VCA (feedback). Rectified volts, minus the ratio network's offset, charge a timing capacitor
// through the attack resistor and a diode; that capacitor voltage IS the gain reduction in dB. Solved implicitly every sample.
static const double S_AA[8]={4.34,8.686,17.37,26.06,34.7,78.17,165.0,420.0}, S_TO[8]={-4.72,-2.62,-.94,0,.58,2.38,3.1,3.5}, S_SF[8]={.16,.13,.05,.018,.014,.006,.003,.0015};
static const double S_RA[7]={820,2700,8200,27000,82000,164000,270000}, S_RT[6]={.1,.3,.4,.6,.8,1.2};
struct Swamp { double c1=0,c2=0; double A,iT,ss4,ssA,rk,qb,b,kq,k0; bool two=false,hpf=false; Biquad hf;
  void set(double f,double thr,int ratio,int att,int rel,double hp){ double dt=1/f; A=S_AA[ratio]; iT=1/db2g(thr+S_TO[ratio]); double so=S_SF[ratio]; ss4=4*so*so; ssA=A*so*so; double R1,C1; two=rel==6; if(two){ R1=91000;C1=6.8e-6; } else { C1=.47e-6; R1=S_RT[rel]/2.302585/C1; }
    b=dt/(R1*C1); qb=1/(1+b); double kk; if(two){ double R2=750000,C2=.47e-6; kk=1/(C2/dt+1/R2+qb/R1); k0=kk*C2/dt; kq=kk*qb/R1; } else { kk=dt/C1*qb; k0=qb; kq=0; } rk=S_RA[att]/kk;
    bool on=hp>21; if(on){ if(!hpf) hf.clear(); hf.hp(hp,.7071,f); } hpf=on; }
  SQ_INL double tgt(double g,double v,double&d){ double e1=v*expd(-g*K20),e=e1-1,r=rt(e*e+ss4); d=-K20*e1*.5*(1+e/r)*A; return A*.5*(e+r)-ssA/(r*.5+1.0); }
  SQ_INL double side(V x){ if(hpf) x=hf(x); return top(vabs(x)+V(.014)*x)*iT; }   // 2.8 % half-wave imbalance, as on the real card
  // Auto: .47uF with 750k across it, feeding a 6.8uF reservoir through 91k. Short hits empty into the reservoir in ~100 ms,
  // sustained compression fills the reservoir and then takes many seconds to let go.
  SQ_INL double step(double v){ double g0=k0*c2+kq*c1,d,g=g0,t=tgt(g0,v,d); if(t>g0) for(int n=0;n<4;n++){ if(n) t=tgt(g,v,d); double q=((g-g0)*rk+g-t)/(rk+1-d); g-=q; if(g<g0){ g=g0; } if(fab(q)<1e-5) break; }
    c2=g; if(two) c1=(c1+b*g)*qb; else c1=0; return g; }
  void relax(int n){ for(int i=0;i<n;i++){ c2=k0*c2+kq*c1; if(two) c1=(c1+b*c2)*qb; } }   // release only, for when the rest of the engine is asleep
  static SQ_INL V vca(V x){ return x+x*x*(V(.00060)-V(.00010)*x); }
  SQ_INL double run(V*s,int n,double gm){ double pk=0; for(int j=0;j<n;j++){ double g=step(side(s[j])); pk=mx(pk,g); s[j]=vca(s[j])*V(expd(-g*K20)*gm); } return pk; } };

// ================================================================ STOMP: API 2500
// True RMS detector with the Thrust filter in front, OLD = listens to the output, NEW = listens to the input.
static const double A_RR[7]={1.5,2,3,4,6,10,40}, A_AT[7]={.00003,.0001,.0003,.001,.003,.01,.03}, A_KN[3]={.5,6,14}, A_Z[4]={28,160,900,5100};
struct Stomp { double m=1e-12,gr=0; double T,R,kn,ik,aa,ar,mth,sl1,so,tg=1,pf,pr; int thrust=-1; bool old=false; Pole tp[4]; Biquad sf[2]; V ph=V(0.);
  void set(double f,double thr,int ratio,int att,double relS,int knee,int thr_,bool o){ T=thr; R=A_RR[ratio]; kn=A_KN[knee]; ik=1/(2*kn); old=o; aa=onep(f,A_AT[att]*2); ar=onep(f,relS/2.302585); sl1=1-1/R; so=mn(R-1,30); mth=db2g(2*(T-kn/2)); pf=157/f; pr=1-12/f;
    if(thrust!=thr_){ for(auto&q:tp) q.clear(); for(auto&q:sf) q.clear(); thrust=thr_; }
    // LOUD: +10 dB/decade across the audio band, four staggered pole/zero pairs, unity at 1 kHz
    for(int i=0;i<4;i++) tp[i].pz(A_Z[i]*2.38,A_Z[i],f); tg=db2g(12.85); sf[0].shelf(110,-4,false,f,.55); sf[1].shelf(5200,3,true,f,.55); }
  SQ_INL double knee(double o){ if(o<=-kn/2) return 0; if(o>=kn/2) return o; double q=o+kn/2; return q*q*ik; }
  SQ_INL double side(V x){ if(thrust==1) x=sf[1](sf[0](x)); else if(thrust==2) x=tp[3](tp[2](tp[1](tp[0](x))))*V(tg); x=x*x; return x.a()+x.b(); }
  SQ_INL double step(double p){
    if(!old){ m+=(p-m)*(p>m?aa:ar); return gr=m<=mth?0:mn(48,sl1*knee(g2db(m)*.5-T)); }
    // OLD: the detector hears its own gain reduction. Solve the loop exactly for this sample instead of using last sample's answer.
    if(gr<=0){ double q=m+(p-m)*(p>m?aa:ar); if(q<=mth){ m=q; return gr=0; } }
    double g=gr,pe=p*expd(-2*K20*g),a=pe>m?aa:ar,c=(1-a)*m; for(int n=0;n<5;n++){ double q=a*pe,x=c+q+1e-14,o=g2db(x)*.5-T,k=o<=-kn/2?0:o>=kn/2?1:(o+kn/2)/kn,h=(so*knee(o)-g)/(1+so*k*q/x); g+=h; if(g<0) g=0; pe=p*expd(-2*K20*g); if(fab(h)<1e-6) break; }
    if(g>48){ g=48; pe=p*expd(-2*K20*g); } m=c+a*pe; return gr=g; }
  // discrete op-amp symmetry (3rd harmonic) plus a little output iron
  SQ_INL V out(V x){ ph=(ph+x*V(pf))*V(pr); return x-V(.00085)*x*x*x-V(.0096)*ph*vabs(ph); }
  SQ_INL double run(V*s,int n,double gm){ double pk=0; for(int j=0;j<n;j++){ double g=step(side(s[j])); pk=mx(pk,g); s[j]=out(s[j]*V(g>0?expd(-g*K20)*gm:gm)); } return pk; } };

// ================================================================ PIT: after JST Bus Glue Andrew Wade Drums, following his own walkthrough
// IN -> PUNCHY -> CLASSIC -> LOW/HIGH -> TRANS SHAPER (both ways) -> SATURATION. Thresholds are fixed: the input level decides where they bite,
// so at zero, with the level set right, it is exactly neutral. No knob is allowed to flatten hits or thin out the low end, even at full.
// Detectors and gains are worked out once per host sample and glide across the oversampled ones.
struct Pit { double pu=0,cl=0,tr=0,lo=0,hi=0,sat=0,thP=0; Biquad ll,dh,lb,hb,tl,pl; Swamp ssl; double g1=0,f1=0,f2=0,es=0,el=0,eh=0; double a1,r1,tf,tfr,ts,tsr,sa,sr_,le; double mk=1,og=1; double Gh=1,Gl=1,wl=0,wh=0,tt=0,wg=0,ws=0,ogc=1; double F=0;
  static SQ_INL V shp(V x){ return x/vsqrt(V(1.)+x*x); }
  static SQ_INL double soft(double o,double k){ if(o<=-k/2) return 0; if(o>=k/2) return o; double q=o+k/2; return q*q/(2*k); }
  static SQ_INL double cap(double d,double c){ double r=d/c; r*=r; return d/rt(rt(1+r*r)); }   // range limit: squeezes up to c dB and no further
  void init(double fs,double f4){ F=f4; a1=onep(fs,.024); r1=onep(fs,.085); tf=onep(fs,.0007); tfr=onep(fs,.055); ts=onep(fs,.020); tsr=onep(fs,.055); sa=onep(fs,.0004); sr_=onep(fs,.110); le=onep(fs,.012); fb=fs;
    ll.lp(135,.6,F); dh.hp(120,.7,fs); lb.bp(82,.72,F); hb.hp(6200,.6,F); tl.hp(3000,.6,F); pl.hp(190,.6,F); } double fb=48000;
  void set(double punchy,double classic,double trans,double low,double high,double satu){ if(lo<=0&&low>0) lb.clear(); if(hi<=0&&high>0) hb.clear(); if(tr==0&&trans!=0){ tl.clear(); f1=f2=0; } if(sat<=0&&satu>0){ pl.clear(); es=0; }
    pu=punchy; cl=classic; tr=trans; lo=low; hi=high; sat=satu; thP=-4-16.5*(pu+rt(pu)); ssl.set(fb,-4-15*(cl+rt(cl)),3,5,0,110);
    mk=db2g(pu*4.6+cl*4.2); og=db2g(-(lo*2.7+hi*1.0+mx(tr,0)*2.0+mn(tr,0)*.6+sat*1.4)); }   // og: tone and snap are levelled here, so turning knobs up does not shove the desk
  double run(V*s,int n){ const double in=n==4?.25:n==2?.5:1; double d=0; V m=s[0]; for(int j=1;j<n;j++) m+=s[j]; m=m*V(in);
    { double lv=top(vabs(dh(m)))+1e-9,t=.80*soft(g2db(lv)-thP,6); g1+=(t-g1)*(t>g1?a1:r1); if(g1>1e-6) d=cap(g1,13); }                       // PUNCHY: 30 ms attack, so sticks and beaters get out first
    { double c=ssl.step(ssl.side(m*V(d>0?expd(-d*K20):1))); d+=cap(c,14); }                                                                 // CLASSIC: the SSL circuit from Swamp, 4:1, slow attack, fast release, shoves the room up
    { double a=expd(-d*.45*K20),h=expd(-d*K20)*mk,l=a*(1+(mk-1)*.45),dh_=(h-Gh)*in,dl=(l-Gl)*in; for(int j=0;j<n;j++){ Gh+=dh_; Gl+=dl; V b=ll(s[j]); s[j]=b*V(Gl)+(s[j]-b)*V(Gh); } Gh=h; Gl=l; }   // the kick's weight takes less than half the squeeze
    if(lo>0||hi>0){ double pl_=0,ph=0,tl_=lo*.90/(1+el*1.6),th=hi*1.25/(1+eh*4),dl=(tl_-wl)*in,dh_=(th-wh)*in; const bool L=lo>0,H=hi>0; for(int j=0;j<n;j++){ V x=s[j],y=x; if(L){ V a=lb(x); wl+=dl; pl_+=fab(a.a()+a.b()); y+=V(wl)*(a+shp(a*V(2.5)+V(.15)*a*vabs(a))*V(.05)); } if(H){ V c=hb(x); wh+=dh_; ph+=fab(c.a()+c.b()); y+=V(wh)*(c+shp(c*V(3.))*V(.04)); } s[j]=y; }
      el+=(pl_*.5*in-el)*le; eh+=(ph*.5*in-eh)*le; wl=tl_; wh=th; } else { wl=wh=0; }
    if(tr!=0){ double p=0; for(int j=0;j<n;j++) p=mx(p,top(vabs(s[j]))); f1+=(p-f1)*(p>f1?tf:tfr); f2+=(p-f2)*(p>f2?ts:tsr); double t=f1>1e-5?clampd((f1-f2)/f1,0,1):0; t*=t; double dt=(t-tt)*in;
      for(int j=0;j<n;j++){ tt+=dt; V x=s[j],h=tl(x); if(tr>0) s[j]=x+V(tr*1.45*tt)*(x*V(.72)+h*V(.85)+shp(h*V(2.2))*V(.05)); else { double g=1+tr*.78*tt; s[j]=x*V(g)+h*V(tr*.30*tt*g); } } tt=t; }   // up: snap, with extra top end and a touch of grit on the hit only. down: calms pokey samples
    if(sat>0){ V b[4]; double p=0; for(int j=0;j<n;j++){ b[j]=pl(s[j]); p=mx(p,top(vabs(b[j]))); } es+=(p-es)*(p>es?sa:sr_); double g=1/(es+.010),w=(sat*sat*.30+sat*.10)*rt(mn(es,1)*.10)*2.2,dg=(g-wg)*in,dw=(w-ws)*in;
      for(int j=0;j<n;j++){ wg+=dg; ws+=dw; V x=b[j]*V(wg),x2=x*x; s[j]+=V(ws)*(V(.72)*x+V(.28)*shp(x*V(1.3)+V(.15)*x2/(V(1.)+x2))); } wg=g; ws=w; }   // SATURATION: a smashed, driven copy tucked under, so cymbals and room come forward. Mostly level, only part grit
    { double dg=(og-ogc)*in; for(int j=0;j<n;j++){ ogc+=dg; s[j]=s[j]*V(ogc); } ogc=og; } return d; } };

// ================================================================ THUMP and SIZZLE
struct Thump { double amt=0; Biquad k0,k1,bo; double ef=0,es=0,duck=0,af,rf,as,rs,ad,rd,G=1,B=0;
  void init(double fs,double F){ k0.lp(200,.541,F); k1.lp(200,1.307,F); bo.bp(58,1.1,F); af=onep(fs,.0015); rf=onep(fs,.070); as=onep(fs,.030); rs=onep(fs,.160); ad=onep(fs,.006); rd=onep(fs,.110); }
  void set(double a){ if(amt<=0&&a>0){ k0.clear(); k1.clear(); bo.clear(); ef=es=duck=0; G=1; B=0; } amt=a; }
  void run(V*s,int n){ if(amt<=0) return; const double in=n==4?.25:n==2?.5:1; V a[4]; double e=0; for(int j=0;j<n;j++){ a[j]=k1(k0(s[j])); e+=top(vabs(a[j])); } e*=in; ef+=(e-ef)*(e>ef?af:rf); es+=(ef-es)*(ef>es?as:rs);
    double hit=ef>1e-4?clampd((ef-es*.72)/ef,0,1)*clampd(ef*9,0,1):0,body=amt*(.35+1.15*hit)*1.25;                          // body: extra 58 Hz weight that blooms with each hit
    double t=amt*4.5*clampd(ef*2.6,0,1); duck+=(t-duck)*(t>duck?ad:rd); double g=expd(-duck*K20),dg=(g-G)*in,db=(body-B)*in; for(int j=0;j<n;j++){ G+=dg; B+=db; s[j]=a[j]+(s[j]-a[j])*V(G)+bo(a[j])*V(B); } G=g; B=body; } };  // pump: everything above the kick leans back, then breathes in
struct Sizzle { double amt=0,F=192000; Biquad h,al,ml; double e=0,a,r,G=0;
  void init(double fs,double f4){ F=f4; h.hp(6800,.62,F); ml.bp(3900,1.5,F); a=onep(fs,.0006); r=onep(fs,.090); }
  void set(double v){ v=v>0?1.1*v*(1.35-.35*v)*(1/1.1)*1.08:0; if(amt<=0&&v>0){ h.clear(); al.clear(); ml.clear(); G=e=0; } amt=v; al.shelf(11500,v*3.2,true,F,.6); }
  void run(V*s,int n){ if(amt<=0) return; const double in=n==4?.25:n==2?.5:1; V x[4]; double p=0; for(int j=0;j<n;j++){ x[j]=h(s[j]); p=mx(p,top(vabs(x[j]))); } e+=(p-e)*(p>e?a:r); double lv=g2db(e+1e-6);
    double up=clampd((-16-lv)*.5,-5,6),gate=clampd((lv+72)/14,0,1),g=amt*gate*(db2g(up*amt)*1.15-.15*(1-amt))*.46,dg=(g-G)*in;              // lifts quiet shimmer, backs off when a crash gets loud
    for(int j=0;j<n;j++){ G+=dg; s[j]=al(s[j]-ml(s[j])*V(amt*.22)+x[j]*(V(G)+vabs(x[j])*V(amt*.25))); } G=g; } };

// ================================================================ whole plugin
enum P { INPUT, MODE, MIX, OUTPUT, THUMP, SIZZLE, DRIVE, DESK,   S_THR,S_RATIO,S_ATT,S_REL,S_HPF,S_MAKE,   A_THR,A_RATIO,A_ATT,A_REL,A_KNEE,A_THRUST,A_OLD,A_MAKE,   P_PUNCH,P_CLASSIC,P_TRANS,P_LOW,P_HIGH,P_SAT,P_MAKE, BYPASS, MATCH, NPARAM };
struct Engine { double fs=48000,F=192000; int os=4,lat=47; double p[NPARAM],c[NPARAM]; Half<39> u1; Half<15> u2; Swamp sw; Stomp st; Pit pt; Thump tp; Sizzle sz; Desk dk; double gi=1,go=1,gm=1,mixS=1,g1=1,g2=1,g3=1,wet=1; double ti=1,to=1,tm=1,t1=1,t2=1,t3=1; double grOut=0,pkIn=0,pkOut=0,msI=1e-9,msO=1e-9,matchG=1,mg=1; V dd[64]; int ddp=0; V hz[2]; int hp_=0; Biquad ki[2],ko[2]; double kg=0,km=0,kb=0,kc=0; bool fresh=true,moving=false,still=true; int quiet=0;
  Engine(){ for(int i=0;i<NPARAM;i++) p[i]=0; p[MIX]=1; p[DESK]=1; p[S_THR]=-18; p[S_RATIO]=3; p[S_ATT]=4; p[S_REL]=6; p[S_HPF]=20; p[A_THR]=-18;p[A_RATIO]=3;p[A_ATT]=5;p[A_REL]=.1;p[A_KNEE]=1;p[A_THRUST]=2; p[P_PUNCH]=.35;p[P_CLASSIC]=.25; prep(48000); }
  // Sessions at 88.2/96 kHz need only 2x, 176.4/192 none: the models always run near 192 kHz, so they sound the same and never cost double.
  void prep(double f){ fs=f; os=f<80000?4:f<160000?2:1; F=f*os; lat=os==4?47:os==2?39:0; kg=onep(fs,.012); km=onep(fs,1.2); kb=onep(fs,.006); kc=onep(fs/16,.012); reset(); }
  void reset(){ u1.clear(); u2.clear(); sw=Swamp(); st=Stomp(); pt=Pit(); tp=Thump(); sz=Sizzle(); dk=Desk(); dk.init(F,1.0,1.018); pt.init(fs,F); tp.init(fs,F); sz.init(fs,F); for(int i=0;i<2;i++){ ki[i].clear(); ko[i].clear(); } ki[0].shelf(1500,4,true,fs); ko[0].shelf(1500,4,true,fs); ki[1].hp(38,.5,fs); ko[1].hp(38,.5,fs);
    for(auto&q:dd) q=V(0.); hz[0]=hz[1]=V(0.); msI=msO=1e-9; matchG=mg=1; wet=p[BYPASS]>.5?0:1; fresh=true; still=false; quiet=0; }
  static bool glides(int i){ return i==S_THR||i==S_HPF||i==A_THR||i==THUMP||i==SIZZLE||(i>=P_PUNCH&&i<=P_SAT); }
  void apply(unsigned m){ if(m&1) sw.set(F,c[S_THR],(int)c[S_RATIO],(int)c[S_ATT],(int)c[S_REL],c[S_HPF]); if(m&2) st.set(F,c[A_THR],(int)c[A_RATIO],(int)c[A_ATT],mx(.05,c[A_REL]),(int)c[A_KNEE],(int)c[A_THRUST],c[A_OLD]>.5); if(m&4) pt.set(c[P_PUNCH],c[P_CLASSIC],c[P_TRANS],c[P_LOW],c[P_HIGH],c[P_SAT]); if(m&8) tp.set(c[THUMP]); if(m&16) sz.set(c[SIZZLE]); }
  static unsigned owner(int i){ return i>=S_THR&&i<=S_HPF?1u:i>=A_THR&&i<=A_OLD?2u:i>=P_PUNCH&&i<=P_SAT?4u:i==THUMP?8u:i==SIZZLE?16u:0u; }
  void gains(){ ti=db2g(p[INPUT]); to=db2g(p[OUTPUT]); int m=(int)p[MODE]; tm=db2g(m==0?p[S_MAKE]:m==1?p[A_MAKE]:p[P_MAKE]); double D=p[DRIVE]; t1=db2g(D); double Q=D*(.92-.30*D/36); t2=db2g(-Q*.55); t3=db2g(-Q*.45); still=false; }
  void set(int i,double v){ if(i>=0&&i<NPARAM&&p[i]!=v&&v-v==0){ p[i]=v; if(!fresh) moving=true; } }   // just a note to self: the work happens in control(), at most once per 16 samples
  void control(){ unsigned m=0; if(fresh){ for(int i=0;i<NPARAM;i++) c[i]=p[i]; gains(); gi=ti;go=to;gm=tm;mixS=p[MIX];g1=t1;g2=t2;g3=t3; apply(31); fresh=moving=false; return; } if(!moving) return; moving=false;
    for(int i=0;i<NPARAM;i++) if(c[i]!=p[i]){ m|=owner(i); if(glides(i)){ double d=p[i]-c[i],e=(i==S_THR||i==A_THR||i==S_HPF)?.02:.0005; if(fab(d)<e) c[i]=p[i]; else { c[i]+=d*kc; moving=true; } } else c[i]=p[i]; } gains(); if(m) apply(m); }
  static SQ_INL void glide(double&x,double t,double k,bool&b){ double d=t-x; if(fab(d)<1e-7*(1+fab(t))) x=t; else { x+=d*k; b=false; } }
  SQ_INL void core(V*s){ const int n=os; if(!still){ still=true; glide(gi,ti,kg,still); glide(go,to,kg,still); glide(gm,tm,kg,still); glide(mixS,p[MIX],kg,still); glide(g1,t1,kg,still); glide(g2,t2,kg,still); glide(g3,t3,kg,still); }
    V dry[4]; const bool blend=mixS!=1; for(int j=0;j<n;j++){ s[j]=s[j]*V(gi); dry[j]=s[j]; } int m=(int)c[MODE]; double g;
    if(m==0) g=sw.run(s,n,gm); else if(m==1) g=st.run(s,n,gm); else { g=pt.run(s,n); for(int j=0;j<n;j++) s[j]=s[j]*V(gm); } if(g>grOut) grOut=g; grNow=g;
    if(blend) for(int j=0;j<n;j++) s[j]=dry[j]+(s[j]-dry[j])*V(mixS); tp.run(s,n); sz.run(s,n); if(c[DESK]>.5) for(int j=0;j<n;j++) s[j]=dk(s[j],g1,g2,g3); for(int j=0;j<n;j++) s[j]=s[j]*V(go); } double grNow=0;
  // True when the last quarter second was silent in and out and the compressor has let go: the whole engine then costs nothing until sound returns.
  bool asleep()const{ return quiet>(int)(fs*.25); }
  void process(float*L,float*R,int n){ Denorm guard; (void)guard; for(int i=0;i<n;i+=16) chunk(L+i,R+i,n-i<16?n-i:16); }
  void chunk(float*L,float*R,int n){ float ip=0; for(int i=0;i<n;i++){ float a=L[i]<0?-L[i]:L[i],b=R[i]<0?-R[i]:R[i]; if(!(a<1e6f)){ L[i]=0; a=0; } if(!(b<1e6f)){ R[i]=0; b=0; } if(a>ip) ip=a; if(b>ip) ip=b; } pkIn=mx(pkIn,ip);
    control(); const double tw=p[BYPASS]>.5?0:1; if(ip>1e-7f) quiet=0; else if(asleep()){ if((int)c[MODE]==0&&sw.c2>1e-4){ sw.relax(n*os); grOut=mx(grOut,sw.c2); } for(int i=0;i<n;i++) L[i]=R[i]=0; return; }
    if(tw==0&&wet<1e-4){ wet=0; for(int i=0;i<n;i++){ dd[ddp]=V(L[i],R[i]); V y=dd[(ddp-lat+64)&63]; ddp=(ddp+1)&63; L[i]=(float)y.a(); R[i]=(float)y.b(); } pkOut=mx(pkOut,ip); return; }   // fully bypassed: just the matching delay
    mg=p[MATCH]>.5?(msI>1e-7?clampd(rt(msI/(msO+1e-12)),.06,8):matchG):1; double op=0; V tot=V(0.);
    for(int i=0;i<n;i++){ V x(L[i],R[i]),s[4],o; dd[ddp]=x; V y=dd[(ddp-lat+64)&63]; ddp=(ddp+1)&63;
      if(os==4){ V a,b; u1.upsample(x,a,b); u2.upsample(a,s[0],s[1]); u2.upsample(b,s[2],s[3]); core(s); V q0=u2.downsample(hz[0],hz[1]),q1=u2.downsample(s[0],s[1]); hz[0]=s[2]; hz[1]=s[3]; o=u1.downsample(q0,q1); }   // two samples of delay make the total a whole number
      else if(os==2){ u1.upsample(x,s[0],s[1]); core(s); o=u1.downsample(s[0],s[1]); } else { s[0]=x; core(s); o=s[0]; }
      V a=ki[1](ki[0](y)),b=ko[1](ko[0](o)); a=a*a; b=b*b; msI+=(a.a()+a.b()-msI)*km; msO+=(b.a()+b.b()-msO)*km; matchG+=(mg-matchG)*km*4; wet+=(tw-wet)*kb;   // loudness match listens the way ears do (BS.1770 weighting)
      o=wet>.99999?o*V(matchG):y+(o*V(matchG)-y)*V(wet); op=mx(op,top(vabs(o))); tot+=o; L[i]=(float)o.a(); R[i]=(float)o.b(); }
    pkOut=mx(pkOut,op); double z=tot.a()+tot.b(); if(!(z-z==0)){ reset(); for(int i=0;i<n;i++) L[i]=R[i]=0; return; }   // should never happen; if it does, recover in under a millisecond instead of killing the channel
    if(ip<=1e-7f&&op<1e-6&&((int)c[MODE]==0||grNow<.03)) quiet+=n; else quiet=0; } };
} // namespace sq
