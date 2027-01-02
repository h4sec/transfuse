// Moves the mouse and types, for tests/drive-mac.sh and tests/update-mac.sh.
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void send(CGEventRef e, CGEventFlags f) { CGEventSetFlags(e, f); CGEventPost(kCGHIDEventTap, e); CFRelease(e); usleep(60000); }
// hand window PID | hand click X Y | hand double X Y | hand drag X Y X2 | hand layout [NAME] | hand switch | hand type ASCII | hand key CODE [cmd] [shift]
int main(int n, char **v) {
    if (!strcmp(v[1], "window")) {
        CFArrayRef all = CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, 0);
        for (CFIndex i = 0; i < CFArrayGetCount(all); i++) {
            CFDictionaryRef w = CFArrayGetValueAtIndex(all, i);
            int pid = 0; CGRect r;
            CFNumberGetValue(CFDictionaryGetValue(w, kCGWindowOwnerPID), kCFNumberIntType, &pid);
            CGRectMakeWithDictionaryRepresentation(CFDictionaryGetValue(w, kCGWindowBounds), &r);
            if (pid == atoi(v[2]) && r.size.height > 200) { printf("%.0f %.0f %.0f %.0f\n", r.origin.x, r.origin.y, r.size.width, r.size.height); return 0; }
        }
        return 1;
    }
    if (!strcmp(v[1], "click")) {
        CGPoint p = CGPointMake(atof(v[2]), atof(v[3]));
        CGEventType t[] = {kCGEventMouseMoved, kCGEventLeftMouseDown, kCGEventLeftMouseUp};
        for (int i = 0; i < 3; i++) send(CGEventCreateMouseEvent(0, t[i], p, kCGMouseButtonLeft), 0);
        return 0;
    }
    if (!strcmp(v[1], "double")) {
        CGPoint p = CGPointMake(atof(v[2]), atof(v[3]));
        send(CGEventCreateMouseEvent(0, kCGEventMouseMoved, p, kCGMouseButtonLeft), 0);
        for (int i = 2; i < 6; i++) {
            CGEventRef e = CGEventCreateMouseEvent(0, i % 2 ? kCGEventLeftMouseUp : kCGEventLeftMouseDown, p, kCGMouseButtonLeft);
            CGEventSetIntegerValueField(e, kCGMouseEventClickState, i / 2);
            send(e, 0);
        }
        return 0;
    }
    if (!strcmp(v[1], "drag")) {
        double x = atof(v[2]), to = atof(v[4]), at[] = {x, x, (x + to) / 2, to, to};
        CGEventType t[] = {kCGEventMouseMoved, kCGEventLeftMouseDown, kCGEventLeftMouseDragged, kCGEventLeftMouseDragged, kCGEventLeftMouseUp};
        for (int i = 0; i < 5; i++) send(CGEventCreateMouseEvent(0, t[i], CGPointMake(at[i], atof(v[3])), kCGMouseButtonLeft), 0);
        return 0;
    }
    if (!strcmp(v[1], "layout") && n == 2) {
        char name[200];
        CFStringGetCString(TISGetInputSourceProperty(TISCopyCurrentKeyboardInputSource(), kTISPropertyInputSourceID), name, sizeof name, kCFStringEncodingUTF8);
        return puts(name) < 0;
    }
    if (!strcmp(v[1], "switch")) {   // Command-Space, with the Command key itself, which macOS waits for
        int code[] = {55, 49, 49, 55};
        for (int i = 0; i < 4; i++) send(CGEventCreateKeyboardEvent(0, code[i], i < 2), i < 3 ? kCGEventFlagMaskCommand : 0);
        return 0;
    }
    if (!strcmp(v[1], "layout")) {
        CFStringRef id = CFStringCreateWithFormat(0, 0, CFSTR("com.apple.keylayout.%s"), v[2]);
        CFDictionaryRef want = CFDictionaryCreate(0, (const void **)&kTISPropertyInputSourceID, (const void **)&id, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFArrayRef all = TISCreateInputSourceList(want, true);
        if (!all || !CFArrayGetCount(all)) return 1;
        TISInputSourceRef one = (TISInputSourceRef)CFArrayGetValueAtIndex(all, 0);
        return TISEnableInputSource(one) || TISSelectInputSource(one);
    }
    if (!strcmp(v[1], "type")) {
        for (char *c = v[2]; *c; c++) {
            UniChar u = *c;
            for (int down = 1; down >= 0; down--) {
                CGEventRef e = CGEventCreateKeyboardEvent(0, 0, down);
                CGEventKeyboardSetUnicodeString(e, 1, &u);
                send(e, 0);
            }
        }
        return 0;
    }
    CGEventFlags f = 0;
    for (int i = 3; i < n; i++) f |= strcmp(v[i], "cmd") ? kCGEventFlagMaskShift : kCGEventFlagMaskCommand;
    send(CGEventCreateKeyboardEvent(0, atoi(v[2]), 1), f);
    send(CGEventCreateKeyboardEvent(0, atoi(v[2]), 0), f);
}
