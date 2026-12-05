#pragma once
#include <utility>

namespace hulkpc::sm3 {
// A state snapshot has already been captured. Every path after that point
// must restore both state scopes, even when preparation or Draw throws.
// Mark the draw attempted before entering the callback: a callback may
// submit work and then fail, so replaying the original draw is unsafe.
template<class Status,class Failed,class Prepare,class Draw,class RestoreBank,class RestoreDevice>
Status RunDrawTransaction(Status exceptionStatus,Failed&& failed,Prepare&& prepare,Draw&& draw,
                          RestoreBank&& restoreBank,RestoreDevice&& restoreDevice,
                          bool& attempted,bool& restored) noexcept {
    attempted=false;restored=false;
    Status operation=exceptionStatus;
    try {
        operation=std::forward<Prepare>(prepare)();
        if(!failed(operation)){
            attempted=true;
            operation=std::forward<Draw>(draw)();
        }
    }catch(...){operation=exceptionStatus;}
    Status bank=exceptionStatus,device=exceptionStatus;
    try {bank=std::forward<RestoreBank>(restoreBank)();}catch(...){}
    // Never short-circuit device restoration, even if bank restoration failed.
    try {device=std::forward<RestoreDevice>(restoreDevice)();}catch(...){}
    restored=!failed(bank)&&!failed(device);
    return failed(device)?device:failed(bank)?bank:operation;
}
}
