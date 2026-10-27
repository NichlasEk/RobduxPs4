// Adapted from native/game_activity.cpp. Event values come from host input;
// unlike the upstream clamp, invalid pointer/history indices fail explicitly.
#include "activity_input.h"
#include <vector>
#include <stdexcept>
using namespace jnivm;
namespace {
template<class T> auto to_jni(ENV* e,const std::shared_ptr<T>& p){return JNITypes<std::shared_ptr<T>>::ToJNIType(e,p);}
constexpr jint kSourceTouchscreen=0x1002,kSourceMouse=0x2002,kToolTypeFinger=1,kToolTypeMouse=3;
struct CordialTouchContact {int id;float x,y;};
struct MotionPointer {jint id;jfloat x,y;};
class MotionEvent : public Object {
public:
    jint deviceId = 1;
    jint source = kSourceMouse;
    jint action = 0;
    jlong eventTime = 0, downTime = 0;
    jint flags = 0, metaState = 0, actionButton = 0, buttonState = 0;
    std::vector<MotionPointer> pointers{MotionPointer{0, 0.0f, 0.0f}};
    jint toolType = kToolTypeMouse;
    jfloat vscroll = 0.0f, hscroll = 0.0f;

    const MotionPointer& at(jint index) const {
        if (index < 0 || static_cast<size_t>(index) >= pointers.size()) {
            throw std::out_of_range("motion pointer index");
        }
        return pointers[static_cast<size_t>(index)];
    }

    jint getPointerId(ENV*, jint index) { return at(index).id; }
    jint getToolType(ENV*, jint) { return toolType; }
    jfloat getRawX(ENV*, jint index) { return at(index).x; }
    jfloat getRawY(ENV*, jint index) { return at(index).y; }
    jfloat getXPrecision(ENV*) { return 1.0f; }
    jfloat getYPrecision(ENV*) { return 1.0f; }
    jfloat getAxisValue(ENV*, jint axis, jint index) {
        if (axis == 0) return at(index).x;
        if (axis == 1) return at(index).y;
        if (axis == 9) return vscroll;
        if (axis == 10) return hscroll;
        return 0.0f;
    }
    jlong getHistoricalEventTime(ENV*, jint) { throw std::out_of_range("no motion history"); }
    jfloat getHistoricalAxisValue(ENV*, jint, jint, jint) { throw std::out_of_range("no motion history"); }

    jint getDeviceId(ENV*) { return deviceId; }
    jint getSource(ENV*) { return source; }
    jint getAction(ENV*) { return action; }
    jlong getEventTime(ENV*) { return eventTime; }
    jlong getDownTime(ENV*) { return downTime; }
    jint getFlags(ENV*) { return flags; }
    jint getMetaState(ENV*) { return metaState; }
    jint getActionButton(ENV*) { return actionButton; }
    jint getButtonState(ENV*) { return buttonState; }
    jint getClassification(ENV*) { return 0; }
    jint getEdgeFlags(ENV*) { return 0; }
    jint getHistorySize(ENV*) { return 0; }
    jint getPointerCount(ENV*) { return static_cast<jint>(pointers.size()); }

    static std::shared_ptr<MotionEvent> Create(ENV* env, jfloat x, jfloat y, jint action,
                                               jint buttonState, jint actionButton,
                                               jlong eventTime, jlong downTime) {
        auto p = std::make_shared<MotionEvent>();
        p->pointers[0] = MotionPointer{0, x, y};
        p->action = action;
        p->buttonState = buttonState;
        p->actionButton = actionButton;
        p->eventTime = eventTime;
        p->downTime = downTime;
        to_jni(env, p);
        return p;
    }

    static std::shared_ptr<MotionEvent> CreateScroll(ENV* env, jfloat x, jfloat y, jfloat hscroll,
                                                     jfloat vscroll, jlong eventTime) {
        auto p = std::make_shared<MotionEvent>();
        p->pointers[0] = MotionPointer{0, x, y};
        p->action = 8;
        p->hscroll = hscroll;
        p->vscroll = vscroll;
        p->eventTime = eventTime;
        p->downTime = eventTime;
        to_jni(env, p);
        return p;
    }

    static std::shared_ptr<MotionEvent> CreateTouch(ENV* env, const CordialTouchContact* contacts,
                                                    int count, jint action, jlong eventTime,
                                                    jlong downTime) {
        auto p = std::make_shared<MotionEvent>();
        if (contacts && count > 0) {
            p->pointers.clear();
            p->pointers.reserve(static_cast<size_t>(count));
            for (int i = 0; i < count; ++i) {
                p->pointers.push_back(
                    MotionPointer{(jint)contacts[i].id, contacts[i].x, contacts[i].y});
            }
        }
        p->source = kSourceTouchscreen;
        p->toolType = kToolTypeFinger;
        p->action = action;
        p->eventTime = eventTime;
        p->downTime = downTime;
        to_jni(env, p);
        return p;
    }

    static void Register(ENV* env) {
        env->GetClass<MotionEvent>("android/view/MotionEvent");
        auto c = env->GetClass("android/view/MotionEvent");
        c->HookInstanceFunction(env, "getPointerId", &MotionEvent::getPointerId);
        c->HookInstanceFunction(env, "getToolType", &MotionEvent::getToolType);
        c->HookInstanceFunction(env, "getRawX", &MotionEvent::getRawX);
        c->HookInstanceFunction(env, "getRawY", &MotionEvent::getRawY);
        c->HookInstanceFunction(env, "getXPrecision", &MotionEvent::getXPrecision);
        c->HookInstanceFunction(env, "getYPrecision", &MotionEvent::getYPrecision);
        c->HookInstanceFunction(env, "getAxisValue", &MotionEvent::getAxisValue);
        c->HookInstanceFunction(env, "getHistoricalEventTime", &MotionEvent::getHistoricalEventTime);
        c->HookInstanceFunction(env, "getHistoricalAxisValue", &MotionEvent::getHistoricalAxisValue);
        c->HookInstanceFunction(env, "getDeviceId", &MotionEvent::getDeviceId);
        c->HookInstanceFunction(env, "getSource", &MotionEvent::getSource);
        c->HookInstanceFunction(env, "getAction", &MotionEvent::getAction);
        c->HookInstanceFunction(env, "getEventTime", &MotionEvent::getEventTime);
        c->HookInstanceFunction(env, "getDownTime", &MotionEvent::getDownTime);
        c->HookInstanceFunction(env, "getFlags", &MotionEvent::getFlags);
        c->HookInstanceFunction(env, "getMetaState", &MotionEvent::getMetaState);
        c->HookInstanceFunction(env, "getActionButton", &MotionEvent::getActionButton);
        c->HookInstanceFunction(env, "getButtonState", &MotionEvent::getButtonState);
        c->HookInstanceFunction(env, "getClassification", &MotionEvent::getClassification);
        c->HookInstanceFunction(env, "getEdgeFlags", &MotionEvent::getEdgeFlags);
        c->HookInstanceFunction(env, "getHistorySize", &MotionEvent::getHistorySize);
        c->HookInstanceFunction(env, "getPointerCount", &MotionEvent::getPointerCount);
    }
};

class KeyEvent : public Object {
public:
    jint deviceId = 1;
    jint source = 0x00000101;
    jint action = 0;
    jlong eventTime = 0, downTime = 0;
    jint flags = 0, metaState = 0, modifiers = 0, repeatCount = 0;
    jint keyCode = 0, scanCode = 0, unicodeChar = 0;

    jint getDeviceId(ENV*) { return deviceId; }
    jint getSource(ENV*) { return source; }
    jint getAction(ENV*) { return action; }
    jlong getEventTime(ENV*) { return eventTime; }
    jlong getDownTime(ENV*) { return downTime; }
    jint getFlags(ENV*) { return flags; }
    jint getMetaState(ENV*) { return metaState; }
    jint getModifiers(ENV*) { return modifiers; }
    jint getRepeatCount(ENV*) { return repeatCount; }
    jint getKeyCode(ENV*) { return keyCode; }
    jint getScanCode(ENV*) { return scanCode; }
    jint getUnicodeChar(ENV*) { return unicodeChar; }

    static std::shared_ptr<KeyEvent> Create(ENV* env, jboolean down, jint keyCode, jint scanCode,
                                            jint metaState, jint repeatCount, jint unicodeChar,
                                            jlong eventTime, jlong downTime) {
        auto p = std::make_shared<KeyEvent>();
        p->action = down ? 0 : 1;
        p->keyCode = keyCode;
        p->scanCode = scanCode;
        p->metaState = metaState;
        p->modifiers = metaState;
        p->repeatCount = repeatCount;
        p->unicodeChar = unicodeChar;
        p->eventTime = eventTime;
        p->downTime = downTime;
        to_jni(env, p);
        return p;
    }

    static void Register(ENV* env) {
        env->GetClass<KeyEvent>("android/view/KeyEvent");
        auto c = env->GetClass("android/view/KeyEvent");
        c->HookInstanceFunction(env, "getDeviceId", &KeyEvent::getDeviceId);
        c->HookInstanceFunction(env, "getSource", &KeyEvent::getSource);
        c->HookInstanceFunction(env, "getAction", &KeyEvent::getAction);
        c->HookInstanceFunction(env, "getEventTime", &KeyEvent::getEventTime);
        c->HookInstanceFunction(env, "getDownTime", &KeyEvent::getDownTime);
        c->HookInstanceFunction(env, "getFlags", &KeyEvent::getFlags);
        c->HookInstanceFunction(env, "getMetaState", &KeyEvent::getMetaState);
        c->HookInstanceFunction(env, "getModifiers", &KeyEvent::getModifiers);
        c->HookInstanceFunction(env, "getRepeatCount", &KeyEvent::getRepeatCount);
        c->HookInstanceFunction(env, "getKeyCode", &KeyEvent::getKeyCode);
        c->HookInstanceFunction(env, "getScanCode", &KeyEvent::getScanCode);
        c->HookInstanceFunction(env, "getUnicodeChar", &KeyEvent::getUnicodeChar);
    }
};

}
namespace cordial {
void register_activity_input(ENV* env){MotionEvent::Register(env);KeyEvent::Register(env);}
jobject make_pointer_event(ENV* env,jfloat x,jfloat y,jint action,jint buttons,jlong time){
    auto p=MotionEvent::Create(env,x,y,action,buttons,0,time,time);return reinterpret_cast<jobject>(p.get());
}
jobject make_key_event(ENV* env,bool down,jint key,jint scan,jint meta,jint repeat,jint unicode,jlong time,jlong down_time){
    auto p=KeyEvent::Create(env,down,key,scan,meta,repeat,unicode,time,down_time);return reinterpret_cast<jobject>(p.get());
}
int test_activity_input(){
#define CHECK(x) do{if(!(x))return __LINE__;}while(0)
    VM vm(false,true);auto env=vm.GetEnv();auto* e=vm.GetJNIEnv();register_activity_input(env.get());
    e->PushLocalFrame(32);
    auto p=make_pointer_event(env.get(),17.5f,-8.25f,2,1,9001);auto c=e->GetObjectClass(p);CHECK(c);
    auto integer=[&](const char* name){auto m=e->GetMethodID(c,name,"()I");return m?e->CallIntMethod(p,m):-999;};
    CHECK(integer("getSource")==0x2002&&integer("getAction")==2&&integer("getButtonState")==1&&integer("getPointerCount")==1&&integer("getHistorySize")==0);
    auto axis=e->GetMethodID(c,"getAxisValue","(II)F");CHECK(axis&&e->CallFloatMethod(p,axis,0,0)==17.5f&&e->CallFloatMethod(p,axis,1,0)==-8.25f);
    auto id=e->GetMethodID(c,"getPointerId","(I)I");CHECK(id&&e->CallIntMethod(p,id,0)==0);
    e->CallIntMethod(p,id,1);CHECK(e->ExceptionCheck());e->ExceptionClear();
    auto history=e->GetMethodID(c,"getHistoricalEventTime","(I)J");CHECK(history);e->CallLongMethod(p,history,0);CHECK(e->ExceptionCheck());e->ExceptionClear();
    CHECK(e->CallLongMethod(p,e->GetMethodID(c,"getEventTime","()J"))==9001);
    for(bool down:{true,false}){
        p=make_key_event(env.get(),down,29,30,0x1001,3,0x00e5,9009,9001);c=e->GetObjectClass(p);
        CHECK(integer("getSource")==0x101&&integer("getAction")== (down?0:1)&&integer("getKeyCode")==29&&integer("getScanCode")==30&&integer("getMetaState")==0x1001&&integer("getModifiers")==0x1001&&integer("getRepeatCount")==3&&integer("getUnicodeChar")==0xe5);
        CHECK(e->CallLongMethod(p,e->GetMethodID(c,"getDownTime","()J"))==9001);
        CHECK(e->CallLongMethod(p,e->GetMethodID(c,"getEventTime","()J"))==9009);
    }
    CHECK(!e->ExceptionCheck());e->PopLocalFrame(nullptr);return 0;
#undef CHECK
}
}
