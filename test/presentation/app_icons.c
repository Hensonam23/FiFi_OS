#include <assert.h>
#include <unistd.h>
#include "../../fifi/platform/linux/app_icons.c"
#include "../../fifi/platform/linux/vendor/lodepng.h"

static void text(const char *path,const char *value) {
    FILE *f=fopen(path,"w"); assert(f); fputs(value,f); assert(!fclose(f));
}
static void icon(const char *path,unsigned char r,unsigned char g,unsigned char b) {
    unsigned char rgba[4]={r,g,b,255};
    assert(!lodepng_encode32_file(path,rgba,1,1));
}
static const uint32_t *check(const char *id,const char *title,uint32_t color) {
    uint32_t w=0,h=0;
    const uint32_t *p=fifi_app_icon(id,title,&w,&h);
    assert(p && w==1 && h==1 && *p==color); return p;
}
int main(void) {
    assert(!mkdir(FIFI_APPS_DIR,0700)); assert(!mkdir(FIFI_ICON_DIR,0700));
    text(FIFI_APPS_DIR "/LibreOffice.sh","#!/bin/sh\n");
    icon(FIFI_APPS_DIR "/LibreOffice.png",112,123,139);
    text(FIFI_APPS_DIR "/Steam.sh","#!/bin/sh\n");
    text(FIFI_APPS_DIR "/LibreWolf.sh","#!/bin/sh\n");
    text(FIFI_APPS_DIR "/Code Editor.sh","#!/bin/sh\n");
    icon(FIFI_APPS_DIR "/Steam.png",10,20,30);
    icon(FIFI_APPS_DIR "/LibreWolf.png",40,50,60);
    icon(FIFI_APPS_DIR "/Code Editor.png",70,80,90);
    icon(FIFI_ICON_DIR "/fifi-settings.png",100,110,120);
    assert(!mkdir(FIFI_APPS_DIR "/Code Editor.d",0700));
    assert(!mkdir(FIFI_APPS_DIR "/Code Editor.d/squashfs-root",0700));
    text(FIFI_APPS_DIR "/Code Editor.d/squashfs-root/com.editor.code.desktop",
         "[Desktop Entry]\nName=Code - OSS\nStartupWMClass=Code\n[Other]\nName=Unrelated\n");
    const uint32_t *first=check("steam","Document title",0xff0a141e);
    assert(first==check("steam","New title",0xff0a141e));
    check("org.librewolf.LibreWolf","Steam",0xff28323c); /* identity wins */
    check("","Steam",0xff0a141e); /* rootful XWayland title fallback */
    check("Code","Unsaved file",0xff46505a);
    check("com.editor.code","New document",0xff46505a);
    check("fifi-settings","Settings",0xff646e78);
    char launch[256];
    const char *office_ids[] = {"soffice","libreoffice-writer","libreoffice-calc",
        "org.libreoffice.libreoffice-impress","libreoffice-draw","libreoffice-math",
        "libreoffice-base","libreoffice-startcenter"};
    for (size_t i = 0; i < sizeof office_ids / sizeof office_ids[0]; ++i) {
        check(office_ids[i],"Steam",0xff707b8b);
        assert(fifi_app_launch_path(office_ids[i],"Untitled",launch,sizeof launch));
        assert(!strcmp(launch,FIFI_APPS_DIR "/LibreOffice.sh"));
    }
    assert(!fifi_app_launch_path("libreoffice-other","Unknown",launch,sizeof launch));
    assert(fifi_app_launch_path("steam", "changing game title", launch, sizeof launch));
    assert(!strcmp(launch, FIFI_APPS_DIR "/Steam.sh"));
    assert(fifi_app_launch_path("org.librewolf.LibreWolf", "Steam", launch, sizeof launch));
    assert(!strcmp(launch, FIFI_APPS_DIR "/LibreWolf.sh"));
    assert(fifi_app_launch_path("com.editor.code", "Unsaved", launch, sizeof launch));
    assert(!strcmp(launch, FIFI_APPS_DIR "/Code Editor.sh"));
    assert(fifi_app_launch_path("fifi-settings", "Settings", launch, sizeof launch));
    assert(!strcmp(launch, "/bin/fifi-settings"));
    assert(fifi_app_launch_path("fifi-sysmon", "Changing load", launch, sizeof launch));
    assert(!strcmp(launch, "/bin/fifi-sysmon"));
    assert(!fifi_app_launch_path("steam", "", launch, 4) && !launch[0]);
    assert(!fifi_app_launch_path("../../root/secret", "Missing", launch, sizeof launch));
    uint32_t w,h;
    assert(!fifi_app_icon("../../root/secret","Missing",&w,&h));
    assert(!fifi_app_icon("unrelated","Unrelated",&w,&h));
    icon(FIFI_APPS_DIR "/Steam.png",20,30,40);
    last_scan=0;
    check("steam","Steam",0xff141e28); /* installed icon refresh */
    unsigned char invalid[24]={137,'P','N','G',13,10,26,10,0,0,0,13,'I','H','D','R',0,0,8,1,0,0,0,1};
    FILE *bad=fopen(FIFI_APPS_DIR "/oversize.png","wb"); assert(bad);
    assert(fwrite(invalid,1,sizeof invalid,bad)==sizeof invalid); fclose(bad);
    assert(!fifi_load_icon_png(FIFI_APPS_DIR "/oversize.png",&w,&h));
    unsigned char *rgba=calloc(256*64,4); assert(rgba);
    for(int i=0;i<256*64;i++) {rgba[i*4]=255;rgba[i*4+3]=255;}
    assert(!lodepng_encode32_file(FIFI_APPS_DIR "/Steam.png",rgba,256,64)); free(rgba);
    last_scan=0;
    const uint32_t *p=fifi_app_icon("steam","Steam",&w,&h);
    assert(p && w==128 && h==32 && p[0]==0xffff0000);
    assert(!unlink(FIFI_APPS_DIR "/LibreOffice.sh"));
    last_scan=0;
    assert(!fifi_app_launch_path("soffice","Untitled",launch,sizeof launch));
    for (unsigned i=0; i<124; i++) {
        char path[512]; snprintf(path,sizeof path,FIFI_APPS_DIR "/Tool%u.sh",i);
        text(path,"#!/bin/sh\n");
    }
    last_scan=0;
    for (unsigned i=0; i<124; i++) {
        char id[64]; snprintf(id,sizeof id,"tool%u",i);
        assert(fifi_app_launch_path(id,"Unknown",launch,sizeof launch));
    }
    puts("[app-icon-test] identities, desktop metadata, cache, refresh and bounded thumbnails PASS");
}
