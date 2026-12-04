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

static void cube(float x,float y,float z,float sx,float sy,float sz,unsigned int color) {
    static const short idx[36] = {0,1,2,0,2,3,4,6,5,4,7,6,0,4,5,0,5,1,3,2,6,3,6,7,1,5,6,1,6,2,0,3,7,0,7,4};
    Vertex *v = (Vertex *)sceGuGetMemory(sizeof(Vertex) * 8); int i;
    const float a[8][3]={{-1,-1,-1},{1,-1,-1},{1,1,-1},{-1,1,-1},{-1,-1,1},{1,-1,1},{1,1,1},{-1,1,1}};
    for(i=0;i<8;i++){ v[i].x=x+a[i][0]*sx; v[i].y=y+a[i][1]*sy; v[i].z=z+a[i][2]*sz; v[i].color=color; }
    sceGuDrawArray(GU_TRIANGLES, GU_INDEX_16BIT|GU_VERTEX_32BITF|GU_COLOR_8888|GU_TRANSFORM_3D,36,idx,v);
}

int main(void) {
    SceCtrlData pad;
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
        sceGuStart(GU_DIRECT,displayList); sceGuClear(GU_COLOR_BUFFER_BIT|GU_DEPTH_BUFFER_BIT);
        sceGumMatrixMode(GU_PROJECTION); sceGumLoadIdentity(); sceGumPerspective(55.0f,16.0f/9.0f,0.5f,100.0f);
        sceGumMatrixMode(GU_VIEW); sceGumLoadIdentity();
        ScePspFVector3 eye={px,3.0f+py,pz+7.0f}, center={px,1.0f+py,pz};
        sceGumLookAt(&eye,&center,&(ScePspFVector3){0,1,0});
        sceGumMatrixMode(GU_MODEL); sceGumLoadIdentity();
        sceGuDisable(GU_TEXTURE_2D);
        cube(0,-0.45f,0,12,0.3f,12,0xff383343);
        for(int n=-5;n<=5;n++) { cube((float)n*2,-0.12f,-4,0.035f,0.015f,8,0xff514b5d); cube(-4,-0.12f,(float)n*2,8,0.015f,0.035f,0xff514b5d); }
        /* Broken silhouettes frame the playable clearing. */
        cube(-4.4f,1.2f,-4.0f,0.32f,1.55f,0.38f,0xff514153);
        cube(-4.4f,2.8f,-4.0f,0.48f,0.16f,0.5f,0xff827080);
        cube(4.4f,1.7f,-4.5f,0.30f,2.05f,0.36f,0xff4b3b50);
        cube(4.4f,3.8f,-4.5f,0.46f,0.15f,0.48f,0xff89758a);
        cube(-3.6f,0.85f,-7.0f,0.24f,1.2f,0.28f,0xff392b41);
        cube(3.7f,1.0f,-7.5f,0.26f,1.35f,0.30f,0xff403148);
        /* Temporary low-poly Atheer silhouette with a hood, belt and boots. */
        cube(px,0.95f+py,pz,0.38f,0.85f,0.28f,0xff48a8df);
        cube(px,2.0f+py,pz,0.30f,0.32f,0.30f,0xffd5a47c);
        cube(px,2.26f+py,pz,0.34f,0.11f,0.34f,0xff242033);
        cube(px,0.57f+py,pz,0.40f,0.10f,0.31f,0xffd1a74a);
        cube(px-0.20f,0.10f+py,pz,0.18f,0.15f,0.30f,0xff29243a);
        cube(px+0.20f,0.10f+py,pz,0.18f,0.15f,0.30f,0xff29243a);
        sceGuFinish(); sceGuSync(0,0); sceDisplayWaitVblankStart(); sceGuSwapBuffers();
    }
    sceGuTerm(); return 0;
}
