// Uses the exact independent Win32 host linked by the game. No original assets.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "eor_win32_vulkan_host.h"
#include "RenderDevice.h"
#include "DeviceContext.h"
#include "SwapChain.h"
#include "TextureView.h"
#include "Texture.h"
#include "RefCntAutoPtr.hpp"

int main() {
  const wchar_t* name=L"HulkCloudVulkanProbe";
  WNDCLASSW wc{};
  wc.lpfnWndProc=DefWindowProcW;
  wc.hInstance=GetModuleHandleW(nullptr);
  wc.lpszClassName=name;
  if(!RegisterClassW(&wc))return 10;
  HWND window=CreateWindowExW(0,name,L"Hulk software Vulkan QA",
      WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,640,400,nullptr,nullptr,wc.hInstance,nullptr);
  if(!window)return 11;
  int result=12;
  {
    hulk::eor::gpu::EorWin32VulkanHost host;
    if(host.Create(window)) {
      const auto& adapter=host.Device()->GetAdapterInfo();
      std::printf("adapter=%s vendor=%u\n",adapter.Description,adapter.VendorId);
      if(std::strstr(adapter.Description,"SwiftShader")==nullptr)result=13;
      else if(!host.ResizeToClient())result=14;
      else {
        // Exercise the same offscreen native color -> swapchain path
        // as the game, not just a direct backbuffer clear.
        const auto& extent=host.SwapChain()->GetDesc();
        Diligent::TextureDesc desc{};
        desc.Name="Hulk cloud native color transfer";
        desc.Type=Diligent::RESOURCE_DIM_TEX_2D;
        desc.Width=extent.Width;
        desc.Height=extent.Height;
        desc.Format=extent.ColorBufferFormat;
        desc.BindFlags=Diligent::BIND_RENDER_TARGET | Diligent::BIND_SHADER_RESOURCE;
        Diligent::RefCntAutoPtr<Diligent::ITexture> image;
        host.Device()->CreateTexture(desc,nullptr,&image);
        auto* view=image?image->GetDefaultView(Diligent::TEXTURE_VIEW_RENDER_TARGET):nullptr;
        auto* source=image?image->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE):nullptr;
        if(view && source) {
          const float color[4]={0.12f,0.65f,0.22f,1.0f};
          host.Context()->SetRenderTargets(1,&view,nullptr,Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
          host.Context()->ClearRenderTarget(view,color,Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
          result=host.PresentOriginalColor(source,true)?0:15;
          if(!result)std::puts("SwiftShader Win32 offscreen native color transfer and Present returned success; no gameplay acceptance");
        } else result=16;
      }
    }
  }
  DestroyWindow(window);
  UnregisterClassW(name,wc.hInstance);
  return result;
}
