/* Ufuk, the opening short for Perde. Render in linear radiance, with a
 * moving perspective camera, nested glass and copper, and a gravity-wave
 * sea. The offline authoring tool is independent of the guest. */
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <vector>
#include <algorithm>
using std::min;
using std::max;
constexpr double tau=6.2831853071795864769;
struct V{
    double x,y,z;
    V operator-()const{return {-x,-y,-z};}
    V operator+(V v)const{return {x+v.x,y+v.y,z+v.z};}
    V operator-(V v)const{return {x-v.x,y-v.y,z-v.z};}
    V operator*(double n)const{return {x*n,y*n,z*n};}
    V operator*(V v)const{return {x*v.x,y*v.y,z*v.z};}
    double dot(V v)const{return x*v.x+y*v.y+z*v.z;}
    double mag()const{return sqrt(dot(*this));}
    V unit()const{return *this*(1/mag());}
    V cross(V v)const{return {y*v.z-z*v.y,z*v.x-x*v.z,x*v.y-y*v.x};}
};
static inline double sat(double x){return min(1.,max(0.,x));}
static inline double sq(double x){return x*x;}
static inline double fifth(double x){return x*sq(x)*sq(x);}
static inline V blend(V a,V b,double t){return a+(b-a)*sat(t);}
static inline V mirror(V ray,V n){return ray-n*(2*ray.dot(n));}
constexpr V white{1,1,1},up{0,1,0};
static double ramp(double x){x=sat(x);return x*x*(3-2*x);}
struct Wave{double x,z,k,amp,phase;};
struct Scene{
    V eye,front,right,high,sun,pivot,ring,bead;
    Wave sea[13];
    
    double focus;
    explicit Scene(double s){
        double a=tau*s/18;

        double pan=.38*sin(a-.32);
        eye={sin(pan)*4.2,1.61+.62*cos(a),-cos(pan)*(4.23+.37*cos(a*2))};
        pivot={0,1.40+.074*cos(a*3),0};
        V target={.08*cos(a),1.31,0};
        front=(target-eye).unit();
        right=up.cross(front).unit();
        high=front.cross(right).unit();
        focus=1.29;
        sun=V{.303,.084+.043*cos(a+.5),1.}.unit();
        ring=V{.71*sin(a*2+.2),.49+.19*sin(a),.69*cos(a*2+.2)}.unit();
        bead=pivot+V{.35*sin(2*a-.66),.27*sin(a*3-.7),-.27*cos(2*a-.66)};
        for(int i=0;i<13;i++){
            double dir=(i*.27+1.14*sin(i*2.7+1.9))-.62;
            double k=1.5*pow(1.52,i);
            double omega=sqrt(9.81*k);
            // Integer periods for a seamless loop, nearest deep-water mode.
            double harmonic=round(18*omega/tau);
            sea[i]={k*sin(dir),k*cos(dir),k, .043*pow(.66,i),a*harmonic-.724*i*i};
        }
    }
    V sky(V p)const{
        double h=max(0.,p.y);
        V horizon={1.28,.66,.4},gold={1.,.65,.30};
        V top=blend({.075,.31,.50},{.016,.071,.17},sqrt(h));
        V c=blend(horizon,top,1-exp(-8.2*h));
        double d=max(0.,1.-p.dot(sun));
        c=c+gold*(.85*exp(-9.*d)+2.*exp(-147*d)+3.6*exp(-1200*d)+18*ramp((.00038-d)*16000.));
        if(h<.35&&p.z>.15){
            double u=p.x/p.z;
            double far=.009+.016*sin(u*17.2)+.009*sin(u*48)+.0017*cos(187*u)+.036*sq(sin(u*4+.1));
            double near=.01+.013*sin(u*11.2-1.2)+.008*sin(u*22)+.004*sin(95*u)+.064*sq(sin(u*3.4-.92));
            c=blend(c,{.29,.295,.335},.5*ramp((far-h)*280.));
            c=blend(c,{.037,.146,.197},.8*ramp((near-h)*300.));
            c=c+gold*(.22*exp(-18*d))*ramp((.35-h)/.20)*ramp((p.z-.15)/.4);
        }
        // Narrow, softly graduated highlights on the reverse of the sculpture.
        if(p.z<-.05)c=c+V{.67,.88,1.1}*(1.7*exp(-180*sq(p.x+.52)-5*sq(p.y-.45)));
        return c;
    }
    V water(V o,V p,double &t,V &hit)const{
        double ty=max(.00001,-p.y);
        t=o.y/ty;
        V slope{};
        for(int iter=0;iter<4;iter++){
            hit=o+p*t;
            double h=0;slope={};
            for(int i=0;i<(iter<3?6:13);i++){
                auto &w=sea[i];
                double q=w.x*hit.x+w.z*hit.z-w.phase;
                double amp=w.amp/(1+.000002*w.k*w.k*t*t);
                double z=sin(q),dz=cos(q);
                h+=amp*(z+.088*(1.-2*z*z));
                double f=amp*dz*(1.-.352*z);
                slope.x+=w.x*f;slope.z+=w.z*f;
            }
            if(iter<3)t=max(0.,t+(hit.y-h)/max(ty*.95,ty+slope.dot(p)));
        }
        return V{-slope.x,1,-slope.z}.unit();
    }
    // Signed distance to the circular section of an oriented ring.
    double torus(V q,V &normal)const{
        double a=q.dot(ring);
        V flat=q-ring*a;
        double d=flat.mag();
        V axis=flat*(1/max(d,1.e-9));
        V radial=q-axis*.94;
        double r=radial.mag();
        normal=radial*(1/max(r,1.e-9));
        return r-.198;
    }
    double surface(V o,V p,V &n)const{
        o=o-pivot;
        double b=o.dot(p),c=o.dot(o)-1.14*1.14;
        double disc=b*b-c;
        if(disc<0)return 1.e4;
        double d=sqrt(disc),t=max(0.,-b-d),end=-b+d;
        for(int i=0;i<62&&t<end;i++){
            double s=fabs(torus(o+p*t,n));
            if(s<.000020)return t;
            t+=s;
        }
        return 1.e4;
    }
    V trace(V o,V p,int bounce=0,bool glass=false,bool ocean=true)const{
        if(bounce>7)return sky(p)*.56;
        V normal{};
        double t=surface(o,p,normal);
        bool copper=false;
        V w=o-bead;
        double b=w.dot(p),delta=b*b+.295*.295-w.dot(w);
        if(delta>0){
            double u=-b-sqrt(delta);
            if(u>0&&u<t){t=u;normal=(o+p*t-bead).unit();copper=true;}
        }
        if(t<9000){
            V point=o+p*t;
            if(copper){
                V r=mirror(p,normal);
                double l=max(0.,normal.dot(sun));
                V reflected=trace(point+normal*.0004,r,bounce+1,false,ocean);
                V albedo={1.,.416,.134};
                return albedo*(.07+.25*l)+albedo*reflected*.8+V{1,.78,.45}*(3*pow(max(0.,r.dot(sun)),65));
            }
            V n=glass?-normal:normal;
            double cosI=sat(-p.dot(n));
            double eta=glass?1.49:1/1.49;
            double k=1-eta*eta*(1-cosI*cosI);
            V refl=mirror(p,n);
            double fresnel=k<=0?1.:.039+.961*fifth(1-(glass?sqrt(k):cosI));
            // Prune the reflected branch once its throughput is negligible.
            V a=bounce<3||fresnel>.45?trace(point+n*.00035,refl,bounce+1,glass,ocean):sky(refl);
            if(k>0){
                V ray=p*eta+n*(eta*cosI-sqrt(k));
                V pass=trace(point-n*.00035,ray,bounce+1,!glass,ocean);
                a=blend(pass,a,fresnel);
            }
            V beer=glass?V{exp(-3.7*t),exp(-.67*t),exp(-.13*t)}:white;
            return a*beer+V{.003,.009,.013};
        }
        if(p.y>=-.0001||!ocean)return sky(p);
        V hit;
        double dist;
        V n=water(o,p,dist,hit);
        V reflected=mirror(p,n);
        V env=reflected.y>.001&&dist<24?trace(hit+n*.002,reflected,bounce+1,false,false):sky(reflected);
        double cosine=sat(-n.dot(p));
        double f=.02+.98*fifth(1-cosine);
        V light=V{.004,.085,.118}*(.5+.45*sq(n.y)+.45*sat(n.dot(sun)));
        double shadow=sq(hit.x-.36)+sq(hit.z-.3);
        light=light*(1-.74*exp(-1.2*shadow));
        V color=blend(light,env,f);
        color=color+V{1.,.70,.39}*(4.5*pow(sat(sun.dot(reflected)),500));
        return blend(color,sky({p.x,0.,p.z})*.70,1.-exp(-.0055*dist));
    }
    V sample(double x,double y)const{
        V ray=(front*focus+right*x+high*y).unit();
        V c=trace(eye,ray);
        return c*(1-.32*(x*x+y*y));
    }
};
static unsigned char expose(double x){
    x=max(x,0.);
    double y=x*(2.51*x+.03)/(x*(2.43*x+.59)+.14);
    return (unsigned char)(255*pow(sat(y),1./2.2)+.5);
}
int main(int argc,char **argv){
    if(argc!=6){std::fprintf(stderr,"Usage: ufuk first count fps width samples_per_axis > film.rgb\n");return 2;}
    int first=atoi(argv[1]),count=atoi(argv[2]),fps=atoi(argv[3]),w=atoi(argv[4]),s=atoi(argv[5]);
    if(first<0||count<1||w<64||w>3840||w%16||fps<1||fps>120||s<1||s>8)return 2;
    int h=w*9/16;
    std::vector<unsigned char> pixels(w*h*3);
    for(int i=0;i<count;i++){
        std::vector<Scene> times;
        for(int j=0;j<s*s;j++)times.emplace_back((first+i+((j+.5)/(s*s)-.5)*.4)/fps);
        #pragma omp parallel for schedule(dynamic,4)
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            V c{};
            for(int v=0;v<s;v++)for(int u=0;u<s;u++){
                // Stratify shutter time across a rotated grid for the water highlights.
                int j=(u*s+v)*7%(s*s);
                const Scene &sc=times[j];
                double fx=(x+(u+(v+.5)/s)/s-w*.5)/h,fy=(h*.5-y-(v+1.-(u+.5)/s)/s)/h;
                c=c+sc.sample(fx,fy);
            }
            int k=3*(y*w+x);
            pixels[k]=expose(c.x/(s*s));pixels[k+1]=expose(c.y/(s*s));pixels[k+2]=expose(c.z/(s*s));
        }
        if(std::fwrite(pixels.data(),1,pixels.size(),stdout)!=pixels.size())return 1;
    }
    return 0;
}
