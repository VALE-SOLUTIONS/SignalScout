/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "scout_rid_fields.h"
typedef struct {
    char lines[20][48];
    unsigned first, capacity, count;
    int pixels;
    int (*measure)(const char *);
} scout_rid_page_t;
static void scout_rid_page_line(scout_rid_page_t *p,const char *line) {
    if(p->count>=p->first && p->count-p->first<p->capacity && p->count-p->first<20)
        strcpy(p->lines[p->count-p->first],line);
    p->count++;
}
static void scout_rid_page_field(void *context,const char *key,const char *value) {
    scout_rid_page_t *p=context;char line[48]="";unsigned n=0;
    const char *parts[]={key,": ",value};
    for(unsigned part=0;part<3;part++)for(const char *s=parts[part];*s;s++){
        if(n==47){scout_rid_page_line(p,line);n=0;}
        line[n++]=*s;line[n]=0;
        if(n>1 && p->measure(line)>p->pixels){
            const char last=line[--n];line[n]=0;scout_rid_page_line(p,line);line[0]=last;line[1]=0;n=1;
        }
    }
    if(n)scout_rid_page_line(p,line);
}
