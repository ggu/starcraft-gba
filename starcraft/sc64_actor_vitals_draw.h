/* SPDX-License-Identifier: GPL-3.0-or-later */
static void __attribute__((noinline))
draw_actor_vitals(int x,int top,int width,int hp,int maxhp,
                   int shield,int maxshield,int energy,int maxenergy)
{
    width-=(width-1)%3;
    if (width<13) width=13;
    if (maxhp<=0) return;
    int left=x-width/2,hp_top=top+(maxshield>0?3:0),bottom=hp_top+4;
#if defined(SC_ORIGINAL_SKIRMISH) && !defined(SC64_RACES)
    if (top >= 120 || (top + 4 <= 12 && maxshield <= 0 && maxenergy <= 0)) return;
    /* Preserve the unsigned percent calculation even for oversized save values. */
    int percent = hp >= maxhp && (u32)hp <= UINT32_MAX / 100u ? 100 :
                  hp > 0 ? (int)((u32)hp * 100u / (unsigned)maxhp) : 0;
    int fill;
    if (hp >= maxhp) fill = width;
    else if (hp <= 0) fill = 0;
    else {
        int r = percent * width / 100;
        fill = r < 3 ? 3 : r % 3 > 1 ? r + 3 - r % 3 : r - r % 3;
    }
#else
    int percent=hp>0?(int)((u32)hp*100u/(unsigned)maxhp):0;
#endif
    vital_rect(left,top,width,bottom-top,C_BLACK);
    if (maxshield>0)
        vital_strip(left,top+1,width,vital_fill(shield,maxshield,width),
                    C_BLUE,C_BLUE_DARK);
#if defined(SC_ORIGINAL_SKIRMISH) && !defined(SC64_RACES)
    vital_strip(left,hp_top+1,width,fill,
#else
    vital_strip(left,hp_top+1,width,vital_fill(hp,maxhp,width),
#endif
                percent>=66 ? C_GREEN : percent>=33 ? C_GOLD : C_RED,
                percent>=66 ? C_GREEN_DARK : percent>=33 ? C_GOLD_DARK : C_RED_DARK);
    if (maxenergy>0) {
        vital_rect(left,bottom+1,width,4,C_BLACK);
        vital_strip(left,bottom+2,width,vital_fill(energy,maxenergy,width),
                    C_PURPLE,C_ZERG);
    }
}
