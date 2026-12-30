#pragma once
namespace dango::compat {
// Renderer priority is a policy, not a side effect of whichever draw hook ran
// first. "Uncertain" means a draw may already have reached the driver:
// never issue another lyric draw for this frame.
struct Permissions {bool noDepth,screen,ordinary;};
constexpr Permissions permissions(bool occlusion,bool fallback,bool screen,bool primary,bool camera){
 const bool recover=occlusion&&fallback;
 return {primary&&(!occlusion||recover),recover&&screen,recover&&camera};
}
enum class Submission {Unavailable, Submitted, Uncertain};
enum class Route {Idle, Primary, Waiting, NoDepthWorld, Screen, OrdinaryWorld, Uncertain, Unavailable};

template<class NoDepth,class Screen,class Ordinary>
Route dispatch(bool demand,bool primaryHandled,bool primarySubmitted,bool holdForPrimary,
               bool allowNoDepth,bool allowScreen,bool allowOrdinary,
               NoDepth&& noDepth,Screen&& screen,Ordinary&& ordinary){
 if(!demand)return Route::Idle;
 if(primaryHandled)return primarySubmitted?Route::Primary:Route::Uncertain;
 if(holdForPrimary)return Route::Waiting;
 if(allowNoDepth){
  auto result=noDepth();
  if(result==Submission::Submitted)return Route::NoDepthWorld;
  if(result==Submission::Uncertain)return Route::Uncertain;
 }
 if(allowScreen){
  auto result=screen();
  if(result==Submission::Submitted)return Route::Screen;
  if(result==Submission::Uncertain)return Route::Uncertain;
 }
 if(allowOrdinary){
  auto result=ordinary();
  if(result==Submission::Submitted)return Route::OrdinaryWorld;
  if(result==Submission::Uncertain)return Route::Uncertain;
 }
 return Route::Unavailable;
}
}
