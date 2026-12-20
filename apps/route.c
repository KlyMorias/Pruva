/* Rota: join 25 islands by rotating the sea routes. A spanning tree with a
 * bounded number of quarter-turns guarantees a solution to every puzzle. */
#include "apps.h"
enum {N=5,TILES=N*N,ORIGIN=TILES/2};
enum {ROTATE=1,NEW,RESTART,HINT,UNDO};
static u8 paths[TILES],solution[TILES],initial[TILES],connected[TILES];
static int selected,moves,linked,undo_count;
static int undo_cell[128];static u8 undo_path[128];
static int hints;
static bool won;
static const int dx[]={0,1,0,-1},dy[]={-1,0,1,0};

static int next(int p,int dir){
    int x=p%N+dx[dir],y=p/N+dy[dir];
    return x>=0&&y>=0&&x<N&&y<N?y*N+x:-1;
}
static int turn(int bits){return ((bits<<1)|(bits>>3))&15;}
static void flood(int cell){
    connected[cell]=1;linked++;
    for(int i=0;i<4;i++){
        int dest=next(cell,i);
        if(dest<0||connected[dest]||!(paths[cell]&(1<<i)))continue;
        if(paths[dest]&(1<<(i^2)))flood(dest);
    }
}
static void check(void){
    linked=0;memset(connected,0,sizeof connected);
    flood(ORIGIN);won=linked==TILES;
    if(won){
        if(!hints&&moves&&(!prefs.record||(u32)moves<prefs.record)){prefs.record=moves;fs_change();}
        logf_("Rota solved moves=%d hints=%d\n",moves,hints);
    }
    dirty=true;
}
static void reset(void){selected=ORIGIN;moves=hints=undo_count=0;memcpy(paths,initial,TILES);check();}
static void generate(void){
    memset(solution,0,TILES);
    u8 cells[TILES]={ORIGIN},used[TILES]={0};used[ORIGIN]=1;
    for(int n=1;n<TILES;n++){
        int options[TILES*4],count=0;
        for(int j=0;j<n;j++)for(int i=0;i<4;i++){
            int v=next(cells[j],i);
            if(v>=0&&!used[v])options[count++]=4*cells[j]+i;
        }
        int e=options[random32()%count],from=e/4,dir=e%4,to=next(from,dir);
        solution[from]|=1<<dir;solution[to]|=1<<(dir^2);cells[n]=to;used[to]=1;
    }
    for(int i=0;i<TILES;i++){
        int r=random32()%4;initial[i]=solution[i];
        while(r--)initial[i]=turn(initial[i]);
    }
    int k=0;while(k<TILES&&initial[k]==15)k++;
    if(k<TILES&&initial[k]==solution[k])initial[k]=turn(initial[k]);
    reset();
}
static void rotate(int i,int times){
    if(won)return;
    if(undo_count==COUNT(undo_cell)){
        memmove(undo_cell,undo_cell+1,(undo_count-1)*sizeof(int));
        memmove(undo_path,undo_path+1,undo_count-1);undo_count--;
    }
    selected=i;undo_cell[undo_count]=i;undo_path[undo_count++]=paths[i];
    while(times--)paths[i]=turn(paths[i]);
    moves++;check();
}
void game_begin(int arg){(void)arg;if(!linked)generate();}
void game_tick(void){}
void game_draw(Rect r){
    bool short_view=r.h<420;
    int cw=min((r.h-(short_view?117:148))/N,(r.w-60)/N);
    int x=cx(r)-cw*N/2,y=r.y+(short_view?56:78);
    int top=r.y+(short_view?26:31);
    char buf[120];FMT(buf,"%d / 25 ada",linked);
    text(r.x+23,top,B18,th.ink,buf);
    FMT(buf,"%d hamle",moves);endtext(right(r)-22,top,M14,th.subtle,buf);
    if(!short_view)center(cx(r),r.y+57,M13,th.subtle,"Yolları döndürerek tüm adaları merkeze bağla.");
    Rect sea=box(x-5,y-5,cw*N+10,cw*N+10);
    gradient(sea,18,0x122b52,0x113e61);
    for(int i=0;i<TILES;i++){
        int px=x+i%N*cw,py=y+i/N*cw;
        Rect cell=box(px+2,py+2,cw-4,cw-4);
        bool active=connected[i];
        bool hot=is_hot(ROTATE,i);
        Color route=active?0x64efda:0x7492b4;
        rounded(cell,11,active?0x1c697e:0x234568,hot?255:181);
        int mx=cx(cell),my=cy(cell),line=clamp(cw/10,4,8);
        for(int j=0;j<4;j++)if(paths[i]&(1<<j)){
            int ex=mx+dx[j]*cw/2,ey=my+dy[j]*cw/2;
            rounded(box(min(mx,ex)-line/2,min(my,ey)-line/2,abs_i(mx-ex)+line,abs_i(my-ey)+line),line/2,route,255);
        }
        if(i==ORIGIN){
            circle(mx,my,cw/4,0x1b88ff,255);
            symbol(I_PRUVA,mx-cw/6,my-cw/6,cw/3,WHITE);
        }else{
            circle(mx,my,cw/7,route,255);
            circle(mx,my,max(3,cw/13),active?0xf6ffed:0x1a385c,255);
        }
        if(i==selected||hot)border(cell,11,hot?WHITE:0xffcf68,245);
        hit(cell,ROTATE,i);
    }
    int py=bottom(r)-50;
    if(won){
        Rect b=box(cx(r)-155,cy(sea)-77,310,154);
        panel(b,20,true);center(cx(b),b.y+42,B22,th.ink,"Rota tamamlandı!");
        FMT(buf,"%d hamle   ·   %d ipucu",moves,hints);center(cx(b),b.y+76,M14,th.subtle,buf);
        btn(box(cx(b)-75,b.y+100,150,37),NEW,0,"Yeni rota",S_ARROW,true,false);
    }
    tool(box(r.x+23,py,36,36),UNDO,0,S_UNDO,"Geri al",false);
    tool(box(r.x+65,py,36,36),RESTART,0,S_REFRESH,"Baştan başla",false);
    btn(box(right(r)-232,py,94,36),HINT,0,"İpucu",S_HELP,false,won);
    btn(box(right(r)-128,py,109,36),NEW,0,"Yeni rota",0,true,false);
    if(prefs.record&&r.w>=491){FMT(buf,"En iyi  %u",prefs.record);text(r.x+120,py+18,M13,th.subtle,buf);}
}
void game_event(Event e,Hit h){
    int act=e.type==EV_RELEASE?h.action:0;
    if(e.type==EV_KEY){
        if(e.key==KEY_N)act=NEW;
        if(e.key==KEY_R)act=RESTART;
        if(e.key==KEY_H)act=HINT;
        if(e.key==KEY_Z)act=UNDO;
        if(e.key==KEY_ENTER||e.key==KEY_SPACE){if(won)act=NEW;else rotate(selected,1);}
        if(e.key>=KEY_RIGHT&&e.key<=KEY_UP){
            int d=e.key==KEY_RIGHT?1:e.key==KEY_LEFT?3:e.key==KEY_UP?0:2;
            if(next(selected,d)>=0)selected=next(selected,d);
            dirty=true;
        }
    }
    switch(act){
        case ROTATE:rotate(h.index,e.button==2?3:1);break;
        case NEW:generate();break;
        case RESTART:reset();break;
        case HINT:
            if(!won)for(int i=0;i<TILES;i++){
                int k=(selected+i)%TILES;
                if(paths[k]!=solution[k]){
                    int turns=1,v=turn(paths[k]);while(v!=solution[k]&&turns<4){v=turn(v);turns++;}
                    hints++;rotate(k,turns);break;
                }
            }
            break;
        case UNDO:
            if(undo_count&&!won){
                --undo_count;selected=undo_cell[undo_count];paths[selected]=undo_path[undo_count];moves--;check();
            }
            break;
    }
}
