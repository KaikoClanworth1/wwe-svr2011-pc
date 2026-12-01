#pragma once
#include <cstdint>
namespace svr2011 {
inline uint32_t NativeCalendarMove(uint32_t cell,uint32_t flags){
  if(flags&1)cell=(cell+21)%28;
  if(flags&2)cell=(cell+7)%28;
  if(flags&4)cell=(cell+27)%28;
  if(flags&8)cell=(cell+1)%28;
  return cell;
}
enum NativeEditorAction : uint32_t {EditorUp=1,EditorDown=2,EditorLeft=4,EditorRight=8,EditorConfirm=16,EditorBack=32,EditorPrevMonth=64,EditorNextMonth=128,EditorAcceptName=256,EditorRemove=512,EditorSwap=1024};
inline uint32_t NativeFormMove(uint32_t row,uint32_t count,uint32_t action){
  if(!count)return 0;
  if(action&EditorUp)row=(row+count-1)%count;
  if(action&EditorDown)row=(row+1)%count;
  return row;
}
inline uint32_t NativeCycle(uint32_t value,uint32_t minimum,uint32_t count,int delta){
  return minimum+(value-minimum+count+(delta<0?-1:1))%count;
}
}
