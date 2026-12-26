#include <stdint.h>
#include <assert.h>
typedef uint32_t DWORD;
typedef uintptr_t ULONG_PTR;
#include "../Appearance.h"
int main(void) {
    DWORD samples[] = {0x123456,0x808080,0xffffff,0};
    contrast=saturation=100;
    grade(samples,4);
    assert(samples[0]==0x123456);
    contrast=saturation=150;
    grade(samples,4);
    assert(samples[1]==0x808080 && samples[2]==0xffffff && samples[3]==0);
    for(int c=50;c<=150;c+=5)
        for(int s=50;s<=150;s+=5) {
            contrast=c;saturation=s;
            DWORD p[]={0x808080,0x0000ff,0xff0000,0x00ff00};
            grade(p,4);
            assert(p[0]==0x808080);
            assert((p[1]&255)==(p[2]>>16) || s!=100);
            assert((p[3]&255)==(p[3]>>16));
        }
    return 0;
}
