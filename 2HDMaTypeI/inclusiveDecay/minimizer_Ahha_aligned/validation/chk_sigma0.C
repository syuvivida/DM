// compare the LO sigma0 table with the MadGraph sigma(gg -> A) table of the non-aligned minimizer
#include "../sigma0_table.h"
#include <cmath>
#include <cstdio>
#include <initializer_list>
double s0(double m){int i=0; while(kS0m[i+1]<m) ++i; double t=(m-kS0m[i])/(kS0m[i+1]-kS0m[i]); return std::exp((1-t)*std::log(kS0sigma[i])+t*std::log(kS0sigma[i+1]));}
int main(){ double M[]={410,460,510,560,610,660,700,750,800}, S[]={10.545,5.8431,3.3951,2.0590,1.2922,0.83561,0.60035,0.40591,0.27925};
for(int i=0;i<9;++i) printf("%g MG %g LO %g MG/LO %.4f\n",M[i],S[i],s0(M[i]),S[i]/s0(M[i])); for (double m: {230.,300.,355.,1000.,2000.,3000.}) printf("%g: %g\n", m, s0(m));}
