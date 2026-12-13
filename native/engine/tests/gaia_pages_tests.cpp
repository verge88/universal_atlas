#include "atlas/gaia_pages.hpp"
#include <thread>
#include <iostream>
using namespace ua;
int main(){try{
 auto root=std::filesystem::temp_directory_path()/"ua-gaia-page-test";std::filesystem::create_directories(root);
 {std::ofstream f(root/"index.tsv");f<<"UA-GAIA-PAGES-2\tDR4\na.tsv\t2\t-1\t-1\t9\t1\t1\t11\nb.tsv\t2\t-1\t-1\t9\t1\t1\t12\n";}
 const char* header="UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote\n";
 {std::ofstream f(root/"a.tsv");f<<header<<"Gaia DR4 123\tA\tstar\t270\t0\t10\tESA Gaia DR4\tAppMag=12; Epoch=2017.5; PMRA=1000; PMDEC=0;\nGaia DR4 124\tB\tstar\t270\t0\t11\tESA Gaia DR4\tAppMag=10; Epoch=2017.5;\n";}
 {std::ofstream f(root/"b.tsv");f<<header<<"Gaia DR4 123\tA\tstar\t270\t0\t10\tESA Gaia DR4\tAppMag=12; Epoch=2017.5; PMRA=1000; PMDEC=0;\nGaia DR4 125\tC\tstar\t270\t0\t12\tESA Gaia DR4\tAppMag=11; Epoch=2017.5;\n";}
 bool ok=false;
 {GaiaPages pager(root);Camera c;c.lookAt({0,0,1});
 for(int n=0;n<400;++n){pager.update(c,720,480,3,2018.5);if(pager.residentPages()==2){ok=pager.objects().size()==3&&pager.ids().size()==3&&pager.page()>=1&&pager.release()=="Gaia DR4";for(auto& o:pager.objects())ok=ok&&std::abs(o.position.z-o.distancePc)<1e-8;auto moved=std::find_if(pager.objects().begin(),pager.objects().end(),[](const auto& o){return o.id=="Gaia DR4 123";});ok=ok&&moved!=pager.objects().end()&&moved->position.x>0;break;}std::this_thread::sleep_for(std::chrono::milliseconds(5));}
 c.lookAt({0,0,-1});std::this_thread::sleep_for(std::chrono::milliseconds(550));pager.update(c,720,480,2);ok=ok&&pager.objects().empty()&&pager.residentPages()<=8;
 // Spherical neighbourhood includes sources behind the camera and does
 // not change as the observer rotates, preserving procedural masks.
 for(int n=0;n<400;++n){
  pager.update(c,720,480,3,2018.5,20.);
  if(pager.objects().size()==3)break;
  std::this_thread::sleep_for(std::chrono::milliseconds(5));
 }
 ok=ok&&pager.objects().size()==3;
 auto gen=pager.page();c.lookAt({0,0,1});
 std::this_thread::sleep_for(std::chrono::milliseconds(550));pager.update(c,720,480,3,2018.5,20.);
 ok=ok&&pager.objects().size()==3&&pager.page()==gen;
 std::this_thread::sleep_for(std::chrono::milliseconds(550));pager.update(c,720,480,3,2018.5,5.);
 ok=ok&&pager.objects().empty();
 }
 std::filesystem::remove_all(root);if(!ok)throw std::runtime_error("Gaia multi-page streaming test");std::cout<<"Gaia multi-page streaming passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
