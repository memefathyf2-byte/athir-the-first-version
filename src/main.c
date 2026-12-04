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
static unsigned int __attribute__((aligned(16))) framebuffer[BUF_WIDTH * SCR_HEIGHT];
static unsigned int __attribute__((aligned(16))) depthbuffer[BUF_WIDTH * SCR_HEIGHT];
static float px = 0.0f, pz = 0.0f, vy = 0.0f, yaw = 0.0f;
static int grounded = 1;

typedef struct { unsigned int color; float x,y,z; } Vertex;

static void cube(float x,float y,float z,float sx,float sy,float sz,unsigned int color) {
    static const short idx[36] = {0,1,2,0,2,3,4,6,5,4,7,6,0,4,5,0,5,1,3,2,6,3,6,7,1,5,6,1,6,2,0,3,7,0,7,4};
    Vertex v[8]; int i;
    const float a[8][3]={{-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}};
    for(i=0;i<8;i++){ v[i].x=x+a[i][0]*sx; v[i].y=y+a[i][1]*sy; v[i].z=z+a[i][2]*sz; v[i].color=color; }
    sceGuDrawArray(GU_TRIANGLES, GU_INDEX_16BIT|GU_VERTEX_32BITF|GU_COLOR_8888|GU_TRANSFORM_3D,36,idx,v);
}

int main(void) {
    SceCtrlData pad; float dt=1.0f/60.0f;
    sceGuInit();
    sceGuStart(GU_DIRECT, displayList);
    sceGuDrawBuffer(GU_PSM_8888,(void*)0,BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH,SCR_HEIGHT,(void*)0x88000,BUF_WIDTH);
    sceGuDepthBuffer((void*)0x110000,BUF_WIDTH);
    sceGuOffset(2048-(SCR_WIDTH/2),2048-(SCR_HEIGHT/2));
    sceGuViewport(2048,2048,SCR_WIDTH,SCR_HEIGHT);
    sceGuDepthRange(65535,0); sceGuScissor(0,0,SCR_WIDTH,SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST); sceGuEnable(GU_DEPTH_TEST); sceGuDepthFunc(GU_GEQUAL);
    sceGuShadeModel(GU_SMOOTH); sceGuClearColor(0xff171321); sceGuClearDepth(0); sceGuFinish();
    sceGuSync(0,0); sceDisplayWaitVblankStart(); sceGuDisplay(GU_TRUE);
    sceCtrlSetSamplingCycle(0); sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    while(1) {
        sceCtrlReadBufferPositive(&pad,1);
        float ax=(float)pad.Lx-128.0f, ay=(float)pad.Ly-128.0f;
        if(fabsf(ax)>18 || fabsf(ay)>18) { float speed=0.075f; pz += (ay/128.0f)*speed; px += (ax/128.0f)*speed; }
        if((pad.Buttons & PSP_CTRL_CROSS) && grounded){vy=0.19f;grounded=0;}
        if(!grounded){vy-=0.012f;}
        static float py=0.0f; if(!grounded){py+=vy;if(py<=0){py=0;vy=0;grounded=1;}}
        yaw = 0.0f;
        sceGuStart(GU_DIRECT,displayList); sceGuClear(GU_COLOR_BUFFER_BIT|GU_DEPTH_BUFFER_BIT);
        sceGumMatrixMode(GU_PROJECTION); sceGumLoadIdentity(); sceGumPerspective(55.0f,16.0f/9.0f,0.5f,100.0f);
        sceGumMatrixMode(GU_VIEW); sceGumLoadIdentity();
        ScePspFVector3 eye={px,3.0f+py,pz+7.0f}, center={px,1.0f+py,pz};
        sceGumLookAt(&eye,&center,&(ScePspFVector3){0,1,0});
        sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
        sceGuDisable(GU_TEXTURE_2D);
        cube(0,-0.45f,0,12,0.3f,12,0xff383343);
        for(int n=-5;n<=5;n++) { cube((float)n*2,-0.12f,-4,0.035f,0.015f,8,0xff514b5d); cube(-4,-0.12f,(float)n*2,8,0.015f,0.035f,0xff514b5d); }
        cube(px,0.95f+py,pz,0.38f,0.85f,0.28f,0xff48a8df);
        cube(px,2.0f+py,pz,0.32f,0.32f,0.32f,0xffd5a47c);
        sceGuFinish(); sceGuSync(0,0); sceDisplayWaitVblankStart(); sceGuSwapBuffers();
    }
    sceGuTerm(); return 0;
}
