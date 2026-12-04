#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspctrl.h>
#include <math.h>
#include <string.h>

PSP_MODULE_INFO("ATHIR_STAGE1", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define BUF_WIDTH 512
#define SCR_WIDTH 480
#define SCR_HEIGHT 272
#define LIST_SIZE (256 * 1024)

static unsigned int __attribute__((aligned(16))) displayList[LIST_SIZE / 4];
static float px = 0.0f, pz = 0.0f, vy = 0.0f;
static int grounded = 1;

typedef struct { unsigned int color; float x,y,z; } Vertex;

/* PSP GU vertex colors are packed as ABGR8888 (R is the low byte). */
static unsigned int gu_color(unsigned int c) {
    return (c&0xff00ff00u)|((c&0x000000ffu)<<16)|((c&0x00ff0000u)>>16);
}

static void cube(float x,float y,float z,float sx,float sy,float sz,unsigned int color) {
    static const short idx[36] = {0,1,2,0,2,3,4,6,5,4,7,6,0,4,5,0,5,1,3,2,6,3,6,7,1,5,6,1,6,2,0,3,7,0,7,4};
    Vertex *v = (Vertex *)sceGuGetMemory(sizeof(Vertex) * 8); int i;
    const float a[8][3]={{-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}};
    for(i=0;i<8;i++){ v[i].x=x+a[i][0]*sx; v[i].y=y+a[i][1]*sy; v[i].z=z+a[i][2]*sz; v[i].color=gu_color(color); }
    /* GUM applies the projection/view/model matrices before issuing the draw. */
    sceGumDrawArray(GU_TRIANGLES, GU_INDEX_16BIT|GU_VERTEX_32BITF|GU_COLOR_8888|GU_TRANSFORM_3D,36,idx,v);
}

static void tapered(float x,float y,float z,float bottom,float top,float h,float depth,unsigned int color) {
    static const short idx[36]={0,1,2,0,2,3,4,6,5,4,7,6,0,4,5,0,5,1,3,2,6,3,6,7,1,5,6,1,6,2,0,3,7,0,7,4};
    Vertex *v=(Vertex*)sceGuGetMemory(sizeof(Vertex)*8); int i;
    const float a[8][3]={{-1,-1,-1},{1,-1,-1},{1,-1,1},{-1,-1,1},{-1,1,-1},{1,1,-1},{1,1,1},{-1,1,1}};
    for(i=0;i<8;i++) { float w=(i<4?bottom:top); v[i].x=x+a[i][0]*w; v[i].y=y+a[i][1]*h; v[i].z=z+a[i][2]*depth; v[i].color=gu_color(color); }
    sceGumDrawArray(GU_TRIANGLES,GU_INDEX_16BIT|GU_VERTEX_32BITF|GU_COLOR_8888|GU_TRANSFORM_3D,36,idx,v);
}

static void triangle(Vertex *v,int n,float ax,float ay,float az,float bx,float by,float bz,float cx,float cy,float cz,unsigned int color) {
    v[n].x=ax;v[n].y=ay;v[n].z=az;v[n].color=gu_color(color);
    v[n+1].x=bx;v[n+1].y=by;v[n+1].z=bz;v[n+1].color=gu_color(color);
    v[n+2].x=cx;v[n+2].y=cy;v[n+2].z=cz;v[n+2].color=gu_color(color);
}

static void ellipsoid(float x,float y,float z,float rx,float ry,float rz,unsigned int color) {
    const int slices=8,rings=5; int r,s,n=0;
    Vertex *v=(Vertex*)sceGuGetMemory(sizeof(Vertex)*slices*rings*6);
    for(r=0;r<rings;r++) {
        float p0=-1.5707963f+3.1415926f*(float)r/(float)rings;
        float p1=-1.5707963f+3.1415926f*(float)(r+1)/(float)rings;
        for(s=0;s<slices;s++) {
            float t0=6.2831853f*(float)s/(float)slices,t1=6.2831853f*(float)(s+1)/(float)slices;
            float ax=x+rx*cosf(p0)*cosf(t0), ay=y+ry*sinf(p0), az=z+rz*cosf(p0)*sinf(t0);
            float bx=x+rx*cosf(p1)*cosf(t0), by=y+ry*sinf(p1), bz=z+rz*cosf(p1)*sinf(t0);
            float cx=x+rx*cosf(p1)*cosf(t1), cy=y+ry*sinf(p1), cz=z+rz*cosf(p1)*sinf(t1);
            float dx=x+rx*cosf(p0)*cosf(t1), dy=y+ry*sinf(p0), dz=z+rz*cosf(p0)*sinf(t1);
            triangle(v,n,ax,ay,az,bx,by,bz,cx,cy,cz,color); n+=3;
            triangle(v,n,ax,ay,az,cx,cy,cz,dx,dy,dz,color); n+=3;
        }
    }
    sceGumDrawArray(GU_TRIANGLES,GU_VERTEX_32BITF|GU_COLOR_8888|GU_TRANSFORM_3D,n,0,v);
}

static void draw_ring(float x,float z,float radius,unsigned int color) {
    const int segments=32; int i;
    Vertex *v=(Vertex*)sceGuGetMemory(sizeof(Vertex)*(segments+1));
    for(i=0;i<=segments;i++) {
        float a=6.2831853f*(float)i/(float)segments;
        v[i].x=x+cosf(a)*radius;v[i].y=-0.08f;v[i].z=z+sinf(a)*radius;v[i].color=gu_color(color);
    }
    sceGumDrawArray(GU_LINE_STRIP,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,segments+1,0,v);
}

static void quad2d(float x0,float y0,float x1,float y1,unsigned int color) {
    Vertex *v=(Vertex*)sceGuGetMemory(sizeof(Vertex)*4); int i;
    const float p[4][2]={{x0,y0},{x1,y0},{x1,y1},{x0,y1}};
    for(i=0;i<4;i++){v[i].x=p[i][0];v[i].y=p[i][1];v[i].z=0.0f;v[i].color=gu_color(color);}
    sceGuDrawArray(GU_TRIANGLE_FAN,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D,4,0,v);
}

static void diamond2d(float x,float y,float size,unsigned int color) {
    Vertex *v=(Vertex*)sceGuGetMemory(sizeof(Vertex)*4);
    v[0]=(Vertex){gu_color(color),x,y-size,0};v[1]=(Vertex){gu_color(color),x+size,y,0};
    v[2]=(Vertex){gu_color(color),x,y+size,0};v[3]=(Vertex){gu_color(color),x-size,y,0};
    sceGuDrawArray(GU_TRIANGLE_FAN,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D,4,0,v);
}

static void draw_text(const char *text,int x,int y,int scale,unsigned int color) {
    static const unsigned char glyph[37][5]={
        {2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},
        {7,4,6,4,4},{3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},
        {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{2,5,5,5,2},
        {6,5,6,4,4},{2,5,5,7,3},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},
        {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},{7,1,2,4,7},
        {7,5,5,5,7},{2,6,2,2,7},{6,1,2,4,7},{6,1,2,1,6},
        {0,0,0,0,0},{0,0,0,0,0},{0,0,0,0,0},{0,0,0,0,0},{0,0,0,0,0},{0,0,0,0,0},
        {0,0,0,0,0}
    };
    int cursor=x;
    while(*text) {
        int g=-1; char c=*text++;
        if(c>='A'&&c<='Z')g=c-'A'; else if(c>='0'&&c<='3')g=26+c-'0'; else if(c=='/')g=36;
        if(g>=0)for(int row=0;row<5;row++)for(int col=0;col<3;col++)
            if(glyph[g][row]&(1<<(2-col)))quad2d((float)(cursor+col*scale),(float)(y+row*scale),(float)(cursor+(col+1)*scale),(float)(y+(row+1)*scale),color);
        cursor+=4*scale;
    }
}

static void disk2d(float cx,float cy,float radius,unsigned int color) {
    const int segments=24; int i;
    Vertex *v=(Vertex*)sceGuGetMemory(sizeof(Vertex)*(segments+2));
    v[0]=(Vertex){gu_color(color),cx,cy,0.0f};
    for(i=0;i<=segments;i++) { float a=6.2831853f*(float)i/(float)segments; v[i+1]=(Vertex){gu_color(color),cx+cosf(a)*radius,cy+sinf(a)*radius,0.0f}; }
    sceGuDrawArray(GU_TRIANGLE_FAN,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D,segments+2,0,v);
}

static void draw_title(int ending,int lost,int shards) {
    quad2d(0,0,480,272,0xff171321);
    disk2d(365,74,44,0xff694856); disk2d(365,74,34,0xff8a5a67);
    quad2d(0,207,480,272,0xff28202c);
    for(int i=0;i<6;i++)quad2d((float)(i*84),208, (float)(i*84+52),272,0xff382b3a);
    draw_text("ATHIR",164,68,7,0xffffd58a);
    draw_text("THE FIRST NIGHT",164,126,2,0xffb8a7bc);
    if(ending&&!lost) {
        draw_text("VESSEL DEFEATED",146,164,2,0xff6ee6d8);
        draw_text("PRESS X TO PLAY AGAIN",132,188,2,0xffffd58a);
    } else if(ending&&lost) {
        draw_text("ATHIR FALLEN",166,164,2,0xffff8a93);
        draw_text("PRESS X TO TRY AGAIN",136,188,2,0xffffd58a);
    } else {
        draw_text("THE CITY WENT SILENT",132,158,2,0xff6ee6d8);
        draw_text("ARROWS MOVE  X JUMP",146,178,2,0xffd4c9d5);
        draw_text("A STRIKE  Q AURA  SHIFT RUN",108,197,2,0xffd4c9d5);
        draw_text("PRESS X TO START",160,232,2,0xffffd58a);
    }
    if(ending)draw_text(shards>=3?"3/3":"0/3",216,245,2,0xffffffff);
}

int main(void) {
    SceCtrlData pad;
    static const float shardX[3]={-2.5f,2.4f,0.0f}, shardZ[3]={-1.8f,-3.2f,1.5f};
    int shardTaken[3]={0,0,0},pulseTimer=0,pulseCooldown=0,frame=0,shardCount=0;
    int gameState=0,crossWasDown=0,triangleWasDown=0,squareWasDown=0;
    int enemyHP=3,playerHP=3,attackTimer=0,attackCooldown=0,damageCooldown=0;
    float enemyX=0.0f,enemyZ=-4.1f;
    char progress[4]={'0','/','3','\0'};
    float py=0.0f;
    sceGuInit();
    sceGuStart(GU_DIRECT, displayList);
    sceGuDrawBuffer(GU_PSM_8888,(void*)0,BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH,SCR_HEIGHT,(void*)0x88000,BUF_WIDTH);
    sceGuDepthBuffer((void*)0x110000,BUF_WIDTH);
    sceGuOffset(2048-(SCR_WIDTH/2),2048-(SCR_HEIGHT/2));
    sceGuViewport(2048,2048,SCR_WIDTH,SCR_HEIGHT);
        sceGuDepthRange(65535,0); sceGuScissor(0,0,SCR_WIDTH,SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST); sceGuEnable(GU_DEPTH_TEST); sceGuDepthFunc(GU_GEQUAL);
    sceGuShadeModel(GU_SMOOTH); sceGuClearColor(gu_color(0xff171321)); sceGuClearDepth(0); sceGuFinish();
    sceGuSync(0,0); sceDisplayWaitVblankStart(); sceGuDisplay(GU_TRUE);
    sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    while(1) {
        sceCtrlReadBufferPositive(&pad,1);
        int crossDown=(pad.Buttons&PSP_CTRL_CROSS)!=0;
        int triangleDown=(pad.Buttons&PSP_CTRL_TRIANGLE)!=0;
        int squareDown=(pad.Buttons&PSP_CTRL_SQUARE)!=0;
        int crossPressed=crossDown&&!crossWasDown;
        int trianglePressed=triangleDown&&!triangleWasDown;
        int squarePressed=squareDown&&!squareWasDown;
        crossWasDown=crossDown;triangleWasDown=triangleDown;squareWasDown=squareDown;
        if(gameState==0||gameState==2||gameState==3) {
            sceGuStart(GU_DIRECT,displayList);sceGuClear(GU_COLOR_BUFFER_BIT|GU_DEPTH_BUFFER_BIT);
            sceGuDisable(GU_DEPTH_TEST);draw_title(gameState==2||gameState==3,gameState==3,shardCount);sceGuEnable(GU_DEPTH_TEST);
            sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuSwapBuffers();
            if(crossPressed||(pad.Buttons&PSP_CTRL_START)) {
                if(gameState==2||gameState==3){px=0;pz=0;vy=0;py=0;grounded=1;shardCount=0;pulseTimer=0;pulseCooldown=0;enemyHP=3;playerHP=3;enemyX=0;enemyZ=-4.1f;for(int i=0;i<3;i++)shardTaken[i]=0;}
                gameState=1;
            }
            continue;
        }
        float ax=(float)pad.Lx-128.0f, ay=(float)pad.Ly-128.0f;
        float mx=(fabsf(ax)>18?ax/128.0f:0.0f), mz=(fabsf(ay)>18?ay/128.0f:0.0f);
        if(pad.Buttons&PSP_CTRL_LEFT) mx-=1.0f;
        if(pad.Buttons&PSP_CTRL_RIGHT) mx+=1.0f;
        if(pad.Buttons&PSP_CTRL_UP) mz-=1.0f;
        if(pad.Buttons&PSP_CTRL_DOWN) mz+=1.0f;
        if(mx>1.0f)mx=1.0f;
        if(mx< -1.0f)mx= -1.0f;
        if(mz>1.0f)mz=1.0f;
        if(mz< -1.0f)mz= -1.0f;
        if(mx!=0.0f || mz!=0.0f) { float speed=(pad.Buttons&PSP_CTRL_R1)?0.12f:0.075f; px+=mx*speed; pz+=mz*speed; }
        /* Apartment walls and the closed front door bound the first chapter. */
        if(px>3.2f)px=3.2f;
        if(px< -3.2f)px= -3.2f;
        if(pz>2.0f)pz=2.0f;
        if(pz< -14.2f)pz= -14.2f;
        if(enemyHP>0&&pz< -4.45f)pz= -4.45f;
        if(crossPressed&&grounded){vy=0.19f;grounded=0;}
        if(!grounded){vy-=0.012f;}
        if(!grounded){py+=vy;if(py<=0){py=0;vy=0;grounded=1;}}
        if(pulseCooldown>0)pulseCooldown--;
        int pulseStarted=trianglePressed&&pulseCooldown==0;
        if(pulseStarted){pulseTimer=42;pulseCooldown=150;}
        if(pulseTimer>0)pulseTimer--;
        if(attackCooldown>0)attackCooldown--;
        if(attackTimer>0)attackTimer--;
        if(damageCooldown>0)damageCooldown--;
        if(squarePressed&&attackCooldown==0){
            attackCooldown=28;attackTimer=9;
            float dx=enemyX-px,dz=enemyZ-pz,dist=sqrtf(dx*dx+dz*dz);
            if(enemyHP>0&&dist<2.35f&&dz<0.7f)enemyHP--;
        }
        float edx=px-enemyX,edz=(pz-0.45f)-enemyZ,enemyDist=sqrtf(edx*edx+edz*edz);
        if(enemyHP>0&&shardCount==3&&enemyDist>0.95f&&enemyDist<8.0f){enemyX+=(edx/enemyDist)*0.018f;enemyZ+=(edz/enemyDist)*0.018f;}
        if(enemyHP>0&&shardCount==3&&enemyDist<1.0f&&damageCooldown==0){playerHP--;damageCooldown=65;if(playerHP<=0)gameState=3;}
        if(pulseStarted&&enemyHP>0&&enemyDist<4.2f)enemyHP--;
        frame++;
        for(int i=0;i<3;i++)if(!shardTaken[i]){
            float dx=px-shardX[i],dz=pz-shardZ[i],dist=sqrtf(dx*dx+dz*dz);
            if(dist<0.72f||(pulseTimer>0&&dist<3.8f)){shardTaken[i]=1;shardCount++;}
        }
        if(enemyHP<=0&&shardCount==3&&pz< -13.45f)gameState=2;
        sceGuStart(GU_DIRECT,displayList); sceGuClear(GU_COLOR_BUFFER_BIT|GU_DEPTH_BUFFER_BIT);
        sceGumMatrixMode(GU_PROJECTION); sceGumLoadIdentity(); sceGumPerspective(55.0f,16.0f/9.0f,0.5f,100.0f);
        sceGumMatrixMode(GU_VIEW); sceGumLoadIdentity();
        ScePspFVector3 eye={px,3.0f+py,pz+7.0f}, center={px,1.0f+py,pz};
        sceGumLookAt(&eye,&center,&(ScePspFVector3){0,1,0});
        sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
        sceGuDisable(GU_TEXTURE_2D);
        /* First-night apartment: floor, cracked walls, furniture and the front door. */
        cube(0,-0.52f,-3.0f,8.8f,0.35f,5.6f,0xff302934);
        cube(0,-0.13f,-2.1f,2.2f,0.025f,1.35f,0xff493a43);
        cube(-4.0f,1.45f,-2.5f,0.18f,1.6f,3.6f,0xff433642);
        cube(4.0f,1.45f,-2.5f,0.18f,1.6f,3.6f,0xff433642);
        cube(-2.55f,1.42f,-5.7f,1.45f,1.45f,0.22f,0xff554452);
        cube(2.55f,1.42f,-5.7f,1.45f,1.45f,0.22f,0xff554452);
        cube(0,2.85f,-5.7f,1.25f,0.22f,0.22f,0xff554452);
        cube(-1.10f,1.25f,-5.56f,0.08f,1.3f,0.12f,0xffa17650);
        cube(1.10f,1.25f,-5.56f,0.08f,1.3f,0.12f,0xffa17650);
        cube(0,2.53f,-5.56f,1.18f,0.08f,0.12f,0xffa17650);
        cube(0,1.25f,-5.62f,1.0f,1.20f,0.10f,(enemyHP<=0&&shardCount==3)?0xff263440:0xff60494a);
        cube(0.70f,1.20f,-5.48f,0.055f,0.08f,0.04f,0xffd6aa58);
        /* Living-room silhouettes make the scale read as an actual home. */
        cube(-2.75f,0.32f,-1.3f,0.78f,0.30f,0.52f,0xff49404c);
        cube(-2.75f,0.72f,-1.68f,0.78f,0.46f,0.14f,0xff574652);
        cube(-3.28f,0.55f,-1.3f,0.14f,0.48f,0.52f,0xff62505a);
        cube(-2.20f,0.55f,-1.3f,0.14f,0.48f,0.52f,0xff62505a);
        cube(2.65f,0.48f,-3.15f,0.62f,0.08f,0.44f,0xff785c48);
        cube(2.65f,0.24f,-3.15f,0.08f,0.24f,0.08f,0xff493a43);
        cube(-3.96f,1.72f,-2.7f,0.04f,0.55f,0.78f,0xff45707c);
        cube(-3.90f,1.72f,-2.7f,0.05f,0.66f,0.90f,0xff987b71);
        /* Outside: a narrow ruined street, broken facades and a distant red moon. */
        cube(0,-0.54f,-11.0f,9.0f,0.32f,6.0f,0xff292630);
        cube(0,0.01f,-8.0f,0.12f,0.02f,3.2f,0xff736270);
        ellipsoid(0,6.0f,-20.0f,1.35f,1.35f,0.20f,0xff694856);
        cube(-6.2f,1.3f,-10.0f,0.55f,1.8f,1.4f,0xff382b3a);
        cube(-6.2f,2.65f,-10.0f,0.56f,0.12f,1.4f,0xff806b78);
        cube(6.0f,1.6f,-11.0f,0.62f,2.1f,1.5f,0xff40313e);
        cube(6.0f,3.2f,-11.0f,0.62f,0.12f,1.5f,0xff89758a);
        cube(-6.2f,0.0f,-10.0f,0.07f,0.35f,0.07f,0xff5e515f);
        cube(-6.2f,0.55f,-10.0f,0.04f,0.25f,0.04f,0xffffbd75);
        cube(6.0f,0.0f,-11.0f,0.07f,0.35f,0.07f,0xff5e515f);
        cube(6.0f,0.55f,-11.0f,0.04f,0.25f,0.04f,0xffffbd75);
        cube(-2.0f,-0.12f,-9.0f,0.72f,0.16f,0.34f,0xff594955);
        cube(2.1f,-0.12f,-11.7f,0.85f,0.18f,0.32f,0xff594955);
        /* The neighbor mimic waits by the door until all three aura fragments are found. */
        if(enemyHP>0){
            float enemyBob=sinf((float)frame*0.12f)*0.07f;
            tapered(enemyX,0.90f+enemyBob,enemyZ,0.42f,0.26f,0.82f,0.31f,0xff493346);
            ellipsoid(enemyX,1.62f+enemyBob,enemyZ,0.27f,0.31f,0.25f,0xff362637);
            cube(enemyX-0.20f,1.68f+enemyBob,enemyZ,0.08f,0.22f,0.08f,0xff8a6576);
            cube(enemyX+0.20f,1.68f+enemyBob,enemyZ,0.08f,0.22f,0.08f,0xff8a6576);
            ellipsoid(enemyX,1.62f+enemyBob,enemyZ+0.20f,0.16f,0.19f,0.05f,0xff17131d);
            ellipsoid(enemyX-0.09f,1.64f+enemyBob,enemyZ+0.245f,0.035f,0.028f,0.018f,0xffff657b);
            ellipsoid(enemyX+0.09f,1.64f+enemyBob,enemyZ+0.245f,0.035f,0.028f,0.018f,0xffff657b);
            ellipsoid(enemyX-0.42f,1.05f+enemyBob,enemyZ,0.12f,0.28f,0.12f,0xff362637);
            ellipsoid(enemyX+0.42f,1.05f-enemyBob,enemyZ,0.12f,0.28f,0.12f,0xff362637);
        }
        /* Collectible memory shards; the echo pulse helps reveal nearby ones. */
        for(int i=0;i<3;i++)if(!shardTaken[i]){
            float shardY=0.42f+sinf((float)frame*0.07f+(float)i)*0.06f;
            ellipsoid(shardX[i],shardY,shardZ[i],0.17f,0.34f,0.17f,0xff43d7d2);
            ellipsoid(shardX[i],shardY,shardZ[i],0.08f,0.25f,0.08f,0xffb4fff2);
        }
        if(pulseTimer>0){float r=0.65f+(42-pulseTimer)*0.105f;draw_ring(px,pz,r,0xff59e7e8);}
        /* Atheer foundation model: layered coat, silver hair, aura crest and animated limbs. */
        float moving=(mx!=0.0f||mz!=0.0f)?1.0f:0.0f;
        float run=(pad.Buttons&PSP_CTRL_R1)?1.0f:0.0f;
        float cycle=(float)frame*(run>0.5f?0.42f:0.28f);
        float bob=sinf((float)frame*0.055f)*0.018f+moving*sinf(cycle)*0.055f+(grounded?0.0f:0.025f);
        float stride=moving*sinf(cycle)*0.16f;
        float armSwing=moving*cosf(cycle)*0.18f;
        float attackSwing=attackTimer>0?sinf((float)(9-attackTimer)*0.36f)*0.22f:0.0f;
        float torsoY=1.30f+py+bob;
        tapered(px,0.91f+py+bob,pz,0.42f,0.25f,0.72f,0.27f,0xff283d59);
        tapered(px,1.12f+py+bob,pz+0.02f,0.36f,0.30f,0.42f,0.23f,0xff354f72);
        cube(px,torsoY,pz+0.025f,0.32f,0.33f,0.24f,0xff426b91);
        ellipsoid(px,1.69f+py+bob,pz,0.22f,0.25f,0.21f,0xffc78e74);
        ellipsoid(px,1.78f+py+bob,pz+0.09f,0.255f,0.265f,0.19f,0xffe5e0d8);
        /* Silver back locks and black underlayer keep Atheer's silhouette recognizable. */
        ellipsoid(px-0.20f,1.65f+py+bob,pz+0.12f,0.075f,0.22f,0.12f,0xffd9e1e6);
        ellipsoid(px+0.19f,1.62f+py+bob,pz+0.13f,0.075f,0.23f,0.12f,0xffe9edf0);
        tapered(px-0.13f,1.91f+py+bob,pz+0.02f,0.10f,0.015f,0.20f,0.10f,0xfff2f0e8);
        tapered(px+0.02f,1.96f+py+bob,pz+0.02f,0.10f,0.015f,0.21f,0.10f,0xffdce2e8);
        cube(px,1.47f+py+bob,pz-0.19f,0.20f,0.045f,0.035f,0xff252033);
        cube(px,1.07f+py+bob,pz+0.255f,0.27f,0.16f,0.035f,0xff263b54);
        /* Aura disc fragments on the chest echo the three colors described in the novel. */
        ellipsoid(px-0.11f,1.38f+py+bob,pz+0.285f,0.055f,0.07f,0.025f,0xfff0eee5);
        ellipsoid(px,1.38f+py+bob,pz+0.30f,0.055f,0.07f,0.025f,0xff62db9a);
        ellipsoid(px+0.11f,1.38f+py+bob,pz+0.285f,0.055f,0.07f,0.025f,0xff55b7ed);
        ellipsoid(px-0.40f,torsoY+armSwing,pz,0.14f,0.22f,0.14f,0xff547694);
        ellipsoid(px-0.43f,0.97f+py+bob-armSwing,pz+0.04f,0.12f,0.20f,0.13f,0xff354f72);
        ellipsoid(px+0.40f,torsoY-armSwing+attackSwing,pz,0.14f,0.22f,0.14f,0xff547694);
        ellipsoid(px+0.43f,0.97f+py+bob+armSwing-attackSwing,pz+0.04f,0.12f,0.20f,0.13f,0xff354f72);
        cube(px,0.63f+py+bob,pz+0.27f,0.32f,0.055f,0.035f,0xffd6aa58);
        cube(px-0.18f,0.31f+py+stride,pz,0.14f,0.27f,0.15f,0xff283044);
        cube(px+0.18f,0.31f+py-stride,pz,0.14f,0.27f,0.15f,0xff283044);
        cube(px-0.18f,0.08f+py+stride,pz+0.06f,0.17f,0.10f,0.27f,0xff181a25);
        cube(px+0.18f,0.08f+py-stride,pz+0.06f,0.17f,0.10f,0.27f,0xff181a25);
        cube(px,1.18f+py+bob,pz+0.29f,0.055f,0.20f,0.035f,0xffd6aa58);
        /* A steel blade and a short-lived arc make attacks readable in motion. */
        cube(px+0.59f,1.15f+py+bob-attackSwing,pz-0.04f,0.055f,0.38f,0.06f,0xffb9d7e4);
        cube(px+0.59f,1.52f+py+bob-attackSwing,pz-0.04f,0.08f,0.06f,0.075f,0xffd6aa58);
        if(attackTimer>0)ellipsoid(px,1.12f+py+bob,pz-0.48f,0.62f,0.18f,0.12f,0xff65dce5);
        /* Minimal high-contrast HUD: shard progress and pulse charge. */
        sceGuDisable(GU_DEPTH_TEST);
        quad2d(12,12,164,62,0xff171321);
        draw_text("MEMORY",18,18,2,0xffd4c9d5);
        progress[0]=(char)('0'+shardCount);
        draw_text(progress,112,18,2,0xffffd58a);
        for(int i=0;i<3;i++)diamond2d(30.0f+(float)i*23.0f,48.0f,6.0f,shardTaken[i]?0xffffc66a:0xff625b69);
        quad2d(112,44,150,51,0xff302535);
        quad2d(112,44,112+38*(float)(pulseCooldown==0?1:1-(float)pulseCooldown/150.0f),51,0xff42d6dd);
        draw_text("MIMIC",374,14,2,0xffd4c9d5);
        for(int i=0;i<3;i++)diamond2d(404.0f+(float)i*18.0f,38.0f,5.5f,i<enemyHP?0xffff657b:0xff625b69);
        for(int i=0;i<3;i++)diamond2d(404.0f+(float)i*18.0f,56.0f,5.5f,i<playerHP?0xff67d8c6:0xff625b69);
        if(enemyHP>0){quad2d(332,70,460,76,0xff302535);quad2d(332,70,332+128*(float)enemyHP/3.0f,76,0xffff657b);}
        quad2d(72,236,408,264,0xdd171321);
        if(shardCount<3)draw_text("SEARCH THE APARTMENT",126,246,2,0xffffd58a);
        else if(enemyHP>0)draw_text("DO NOT TRUST THE VOICE",114,246,2,0xffff8a93);
        else draw_text("THE STREET IS OPEN",146,246,2,0xff6ee6d8);
        sceGuEnable(GU_DEPTH_TEST);
        sceGuFinish(); sceGuSync(0,0); sceDisplayWaitVblankStart(); sceGuSwapBuffers();
    }
    sceGuTerm(); return 0;
}
