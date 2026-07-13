#include "../main/game/draughts3d.h"
#include "../main/game/draughts_board.h"
#include <stdio.h>
#include <string.h>
#include <utility>
#include <chrono>
static const int W=320,H=240;
static uint16_t fb[W*H];
static void sw_tri(int x0,int y0,int x1,int y1,int x2,int y2,uint16_t c){
    if(y0>y1){std::swap(x0,x1);std::swap(y0,y1);}
    if(y0>y2){std::swap(x0,x2);std::swap(y0,y2);}
    if(y1>y2){std::swap(x1,x2);std::swap(y1,y2);}
    if(y2==y0)return;
    auto e=[&](int ya,int xa,int yb,int xb,int y)->float{
        if(yb==ya)return (float)xa;
        return xa+(float)(xb-xa)*(y-ya)/(float)(yb-ya);};
    for(int y=y0;y<=y2;++y){
        if(y<0||y>=H)continue;
        float xa=e(y0,x0,y2,x2,y);
        float xb=(y<y1)?e(y0,x0,y1,x1,y):e(y1,x1,y2,x2,y);
        int L=(int)(xa<xb?xa:xb),R=(int)(xa<xb?xb:xa);
        if(L<0)  L=0;
        if(R>=W) R=W-1;
        for(int x=L;x<=R;++x) fb[y*W+x]=c;
    }
}
int main(int argc,char**argv){
    dames::zobrist_init();
    // argv[1] = "eng" ou "intl"
    const bool eng = (argc>1 && argv[1][0]=='e');
    dames::set_variant(eng ? dames::VAR_ENGLISH : dames::VAR_INTERNATIONAL);
    dames::Board b;
    if (argc>2) { if(!b.set_fen(argv[2])){printf("FEN KO\n");return 1;} }
    else        b.set_startpos();

    uint8_t pieces[50]={0};
    for(int i=0;i<dames::nsq();++i) pieces[i]=b.piece_at(i);
    bool targets[50]={false}, path[50]={false};
    targets[16]=targets[17]=true; path[20]=true;

    for(int i=0;i<W*H;++i) fb[i]=(uint16_t)(((28>>3)<<11)|((22>>2)<<5)|(34>>3));
    dames3d::set_fill_triangle(sw_tri);
    dames3d::set_viewport(0,0,320,208);
    if(!dames3d::init()){printf("init KO\n");return 1;}

    auto t0=std::chrono::steady_clock::now();
    for(int i=0;i<30;++i) dames3d::draw_board(pieces, 21, 24, targets, path, false);
    auto t1=std::chrono::steady_clock::now();
    printf("triangles : %d | %.2f ms/frame (x86)\n", dames3d::last_triangle_count(),
           std::chrono::duration<double,std::milli>(t1-t0).count()/30);
    FILE*f=fopen("/tmp/d3d.raw","wb"); fwrite(fb,2,W*H,f); fclose(f);
    return 0;
}
