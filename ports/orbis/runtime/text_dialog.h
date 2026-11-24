#pragma once
#include "activity.h"
#include "monotonic_clock.h"
#include "diagnostic_report.h"
#include <orbis/ImeDialog.h>
#include <orbis/Sysmodule.h>
#include <orbis/UserService.h>
#include <codecvt>
#include <locale>
#include <array>
#include <cstring>
namespace cordial {
// OpenOrbis declares wchar_t pointers, but the platform ABI uses UTF-16.
// Own the buffer until Term, including cancellation and focus replacement.
class TextDialog {
    std::array<char16_t,2049> buffer_{};
    unsigned generation_=0; jlong handle_=0; bool active_=false,opened_=false;
    bool closing_=false,module_loaded_=false;
    unsigned pending_=0;
    MonotonicClock::time_point ready_{};
    static constexpr auto settle=std::chrono::milliseconds(250);
    static constexpr unsigned ime_busy=0x80bc0001u;
    void close(){
        if(active_&&!closing_){
            if(sceImeDialogGetStatus()==ORBIS_DIALOG_STATUS_RUNNING)sceImeDialogAbort();
            closing_=true;
        }
    }
    bool release(){
        auto state=sceImeDialogGetStatus();
        if(state==ORBIS_DIALOG_STATUS_RUNNING)return false;
        if(state!=ORBIS_DIALOG_STATUS_NONE && sceImeDialogTerm()<0)return false;
        active_=false;closing_=false;buffer_.fill(0);
        ready_=MonotonicClock::now()+settle;
        return true;
    }
public:
    ~TextDialog(){close();if(closing_)release();}
    void dismiss(){close();} // Also used by explicitly synthetic round-trip diagnostics.
    bool active()const{return active_;}
    bool opened()const{return opened_;}
    bool tick(ActivityBoundary& activity,void* sync,void* finish,FILE* log,bool may_open=true,void* return_pressed=nullptr){
        auto focus=activity.textbox_snapshot();
        const auto now=MonotonicClock::now();
        if(focus.generation!=pending_){
            pending_=focus.generation;
            ready_=now+settle;
        }
        if(active_&&!closing_&&(!focus.requested||focus.generation!=generation_)){diagnostic_report(log,"TEXT focus changed requested=%d same_field=%d generation=%u previous=%u\n",int(focus.requested),int(focus.handle==handle_),focus.generation,generation_);close();}
        if(closing_){release();return true;}
        if(may_open&&now>=ready_&&!active_&&focus.requested&&focus.generation!=generation_){
            generation_=focus.generation;handle_=focus.handle;
            std::u16string initial;
            try{initial=std::wstring_convert<std::codecvt_utf8_utf16<char16_t>,char16_t>{}.from_bytes(focus.text);}
            catch(...){diagnostic_report(log,"FAIL text initial UTF-8 conversion\n");return false;}
            if(initial.size()>2048){diagnostic_report(log,"FAIL text exceeds dialog capacity\n");return false;}
            std::copy(initial.begin(),initial.end(),buffer_.begin());
            buffer_[initial.size()]=0;
            int user=-1;int status=sceUserServiceGetInitialUser(&user);
            if(status>=0 && !module_loaded_){status=sceSysmoduleLoadModule(ORBIS_SYSMODULE_IME_DIALOG);module_loaded_=status>=0;}
            if(status<0){diagnostic_report(log,"FAIL text module/user status=%x\n",unsigned(status));return false;}
            OrbisImeDialogSetting param{};param.userId=user;param.maxTextLength=2048;
            param.type=focus.password?ORBIS_TYPE_BASIC_LATIN:ORBIS_TYPE_DEFAULT;
            param.inputTextBuffer=reinterpret_cast<wchar_t*>(buffer_.data());
            param.option=16|(focus.password?4:0); // external keyboard, PASSWORD
            param.title=reinterpret_cast<const wchar_t*>(u"Roblox");
            status=sceImeDialogInit(&param,nullptr);
            if(unsigned(status)==ime_busy){
                // The OS can still own the previous dialog after Term succeeds.
                generation_=0;ready_=now+settle;
                return true;
            }
            if(status<0){diagnostic_report(log,"TEXT dialog init=%x; waiting for next focus\n",unsigned(status));return true;}
            active_=true;opened_=true;diagnostic_report(log,"TEXT dialog opened password=%d\n",int(focus.password));
        }
        if(active_&&sceImeDialogGetStatus()==ORBIS_DIALOG_STATUS_STOPPED){
            OrbisDialogResult result{};int status=sceImeDialogGetResult(&result);
            closing_=true;
            if(status<0){buffer_.fill(0);diagnostic_report(log,"FAIL text result=%x\n",unsigned(status));return false;}
            bool ok=true;
            if(result.endstatus==ORBIS_DIALOG_OK){
                const auto end=std::find(buffer_.begin(),buffer_.end(),char16_t(0));
                ok=end!=buffer_.end()&&activity.finish_text(sync,finish,handle_,std::u16string(buffer_.begin(),end),return_pressed);
                diagnostic_report(log,ok?"TEXT callbacks returned; field content unverified\n":"FAIL text commit\n");
            }else diagnostic_report(log,"TEXT cancelled\n");
            release();
            if(!ok && activity.textbox_snapshot().generation!=generation_)return true;
            return ok;
        }
        return true;
    }
};
}
