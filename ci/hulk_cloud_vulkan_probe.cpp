// Uses the exact independent Win32 host linked by the game. No original assets.
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "eor_win32_vulkan_host.h"
#include "RenderDevice.h"
#include "DeviceContext.h"
#include "SwapChain.h"
#include "TextureView.h"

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
        auto* view=host.SwapChain()->GetCurrentBackBufferRTV();
        if(view) {
          const float color[4]={0.12f,0.65f,0.22f,1.0f};
          host.Context()->SetRenderTargets(1,&view,nullptr,Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
          host.Context()->ClearRenderTarget(view,color,Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
          result=host.Present(true)?0:15;
          if(!result)std::puts("SwiftShader Win32 clear and Present returned success; no gameplay acceptance");
        } else result=16;
      }
    }
  }
  DestroyWindow(window);
  UnregisterClassW(name,wc.hInstance);
  return result;
}
