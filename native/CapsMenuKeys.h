#pragma once

// Right clicks on an eligible canvas menu are resolved by its rendered hit rectangles.
inline constexpr wchar_t canvasShapeProperty[]=L"PhotoshopMenu.CanvasShape.v1";
// Published by MenuHost only when its Caps controls accept shortcuts.
inline constexpr wchar_t capsMenuKeysProperty[]=L"PhotoshopMenu.CapsMenuKeys.v1";

// Screen bounds are published before the epoch. Only a fresh outside press
// can start a gesture while the style window is still covering the canvas.
inline constexpr wchar_t shapeExitEpoch[]=L"PhotoshopMenu.ShapeExitEpoch.v1";
inline constexpr wchar_t shapeExitMin[]=L"PhotoshopMenu.ShapeExitMin.v1";
inline constexpr wchar_t shapeExitMax[]=L"PhotoshopMenu.ShapeExitMax.v1";
inline constexpr UINT shapeExitPress=WM_APP+72;
inline HANDLE shapePointHandle(LONG x,LONG y){
    return reinterpret_cast<HANDLE>(ULONG_PTR(MAKELONG(x,y))+1);
}
