#include "uaf.hpp"
#include <vulkan/vulkan.h>
#include <cstring>
#include <iostream>
#include <string>
void check(VkResult r,const char* name){if(r!=VK_SUCCESS)throw std::runtime_error(std::string(name)+" failed: "+std::to_string(r));}
struct Context{
 VkInstance instance{};VkDevice device{};VkBuffer buffer{};VkDeviceMemory memory{};
 VkDescriptorSetLayout layout{};VkDescriptorPool pool{};VkPipelineLayout pipelineLayout{};
 VkShaderModule shader{};VkPipeline pipeline{};VkCommandPool commandPool{};
 ~Context(){
  if(device){vkDeviceWaitIdle(device);if(commandPool)vkDestroyCommandPool(device,commandPool,nullptr);
   if(pipeline)vkDestroyPipeline(device,pipeline,nullptr);if(shader)vkDestroyShaderModule(device,shader,nullptr);
   if(pipelineLayout)vkDestroyPipelineLayout(device,pipelineLayout,nullptr);if(pool)vkDestroyDescriptorPool(device,pool,nullptr);
   if(layout)vkDestroyDescriptorSetLayout(device,layout,nullptr);if(buffer)vkDestroyBuffer(device,buffer,nullptr);
   if(memory)vkFreeMemory(device,memory,nullptr);vkDestroyDevice(device,nullptr);}
  if(instance)vkDestroyInstance(instance,nullptr);
 }
};
int main(int argc,char** argv){try{
 if(argc!=3)throw std::runtime_error("usage: atlas-particle-bake particles.spv particles.uaf");
 Context c;
 VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};app.pApplicationName="Atlas particle baker";app.apiVersion=VK_API_VERSION_1_0;
 VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};ici.pApplicationInfo=&app;check(vkCreateInstance(&ici,nullptr,&c.instance),"instance");
 uint32_t count=0;check(vkEnumeratePhysicalDevices(c.instance,&count,nullptr),"devices");if(!count)throw std::runtime_error("no Vulkan device");
 std::vector<VkPhysicalDevice> devices(count);check(vkEnumeratePhysicalDevices(c.instance,&count,devices.data()),"devices");
 VkPhysicalDevice physical{};uint32_t family=0;
 for(auto dev:devices){uint32_t n=0;vkGetPhysicalDeviceQueueFamilyProperties(dev,&n,nullptr);std::vector<VkQueueFamilyProperties> props(n);vkGetPhysicalDeviceQueueFamilyProperties(dev,&n,props.data());
  for(uint32_t i=0;i<n;++i)if(props[i].queueCount&&(props[i].queueFlags&VK_QUEUE_COMPUTE_BIT)){physical=dev;family=i;break;}if(physical)break;}
 if(!physical)throw std::runtime_error("no compute queue");
 VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(physical,&props);std::cout<<"Vulkan compute device: "<<props.deviceName<<"\n";
 float priority=1.;VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};qci.queueFamilyIndex=family;qci.queueCount=1;qci.pQueuePriorities=&priority;
 VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};dci.queueCreateInfoCount=1;dci.pQueueCreateInfos=&qci;check(vkCreateDevice(physical,&dci,nullptr,&c.device),"device");
 VkQueue queue{};vkGetDeviceQueue(c.device,family,0,&queue);
 constexpr VkDeviceSize bytes=24*256*4*sizeof(float);
 VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};bci.size=bytes;bci.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;bci.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
 check(vkCreateBuffer(c.device,&bci,nullptr,&c.buffer),"buffer");
 VkMemoryRequirements req{};vkGetBufferMemoryRequirements(c.device,c.buffer,&req);
 VkPhysicalDeviceMemoryProperties mem{};vkGetPhysicalDeviceMemoryProperties(physical,&mem);
 uint32_t index=mem.memoryTypeCount;for(uint32_t i=0;i<mem.memoryTypeCount;++i)if((req.memoryTypeBits&(1u<<i))&&(mem.memoryTypes[i].propertyFlags&(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))==(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)){index=i;break;}
 if(index==mem.memoryTypeCount)throw std::runtime_error("no host coherent storage memory");
 VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};mai.allocationSize=req.size;mai.memoryTypeIndex=index;check(vkAllocateMemory(c.device,&mai,nullptr,&c.memory),"memory");check(vkBindBufferMemory(c.device,c.buffer,c.memory,0),"bind memory");
 VkDescriptorSetLayoutBinding binding{};binding.binding=0;binding.descriptorCount=1;binding.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;binding.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT;
 VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};lci.bindingCount=1;lci.pBindings=&binding;check(vkCreateDescriptorSetLayout(c.device,&lci,nullptr,&c.layout),"descriptor layout");
 VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1};VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pci.maxSets=1;pci.poolSizeCount=1;pci.pPoolSizes=&ps;check(vkCreateDescriptorPool(c.device,&pci,nullptr,&c.pool),"descriptor pool");
 VkDescriptorSetAllocateInfo sai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};sai.descriptorPool=c.pool;sai.descriptorSetCount=1;sai.pSetLayouts=&c.layout;VkDescriptorSet set{};check(vkAllocateDescriptorSets(c.device,&sai,&set),"descriptor set");
 VkDescriptorBufferInfo bi{c.buffer,0,bytes};VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=set;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;write.pBufferInfo=&bi;vkUpdateDescriptorSets(c.device,1,&write,0,nullptr);
 VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};plci.setLayoutCount=1;plci.pSetLayouts=&c.layout;check(vkCreatePipelineLayout(c.device,&plci,nullptr,&c.pipelineLayout),"pipeline layout");
 std::ifstream in(argv[1],std::ios::binary|std::ios::ate);auto size=in.tellg();if(!in||size<=0||size>1048576||std::streamoff(size)%4)throw std::runtime_error("invalid SPIR-V");
 std::vector<uint32_t> code(std::size_t(size)/4);in.seekg(0);in.read(reinterpret_cast<char*>(code.data()),std::streamsize(size));if(!in)throw std::runtime_error("SPIR-V read failed");
 VkShaderModuleCreateInfo smci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};smci.codeSize=code.size()*4;smci.pCode=code.data();check(vkCreateShaderModule(c.device,&smci,nullptr,&c.shader),"shader module");
 VkComputePipelineCreateInfo cpci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cpci.layout=c.pipelineLayout;cpci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cpci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cpci.stage.module=c.shader;cpci.stage.pName="main";check(vkCreateComputePipelines(c.device,VK_NULL_HANDLE,1,&cpci,nullptr,&c.pipeline),"compute pipeline");
 VkCommandPoolCreateInfo cmdpi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};cmdpi.queueFamilyIndex=family;check(vkCreateCommandPool(c.device,&cmdpi,nullptr,&c.commandPool),"command pool");
 VkCommandBufferAllocateInfo cbai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};cbai.commandPool=c.commandPool;cbai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;cbai.commandBufferCount=1;VkCommandBuffer cmd{};check(vkAllocateCommandBuffers(c.device,&cbai,&cmd),"command buffer");
 VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};check(vkBeginCommandBuffer(cmd,&begin),"begin");
 vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,c.pipeline);vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,c.pipelineLayout,0,1,&set,0,nullptr);vkCmdDispatch(cmd,96,1,1);
 VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};barrier.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&barrier,0,nullptr,0,nullptr);check(vkEndCommandBuffer(cmd),"end");
 VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;check(vkQueueSubmit(queue,1,&submit,VK_NULL_HANDLE),"submit");check(vkQueueWaitIdle(queue),"wait");
 std::vector<float> data(24*256*4);void* mapped=nullptr;check(vkMapMemory(c.device,c.memory,0,bytes,0,&mapped),"map");std::memcpy(data.data(),mapped,bytes);vkUnmapMemory(c.device,c.memory);
 for(std::size_t i=0;i<24;++i){if(std::abs(data[4*i+1]-1.12f)>.001f||data[4*(255*24+i)+1]<2.f)throw std::runtime_error("particle integration invariant failed");}
 writeUaf(argv[2],24,256,data);std::cout<<"Vulkan dispatched 6144 particle samples\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
