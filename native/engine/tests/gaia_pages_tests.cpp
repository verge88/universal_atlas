#include "atlas/gaia_pages.hpp"
#include <thread>
#include <iostream>
using namespace ua;
int main(){try{
 auto root=std::filesystem::temp_directory_path()/"ua-gaia-page-test";std::filesystem::create_directories(root);
 {std::ofstream f(root/"index.tsv");f<<"UA-GAIA-PAGES-1\npage.tsv\t1\t0\t0\t9\t0\t0\t11\n";}
 {std::ofstream f(root/"page.tsv");f<<"UA-CATALOG-1\tid\tname\tkind\tra_deg\tdec_deg\tdistance_pc\tsource\tnote\nGaia DR3 123\tGaia DR3 123\tstar\t270\t0\t10\tESA Gaia DR3\t\n";}
 bool ok=false;
 {GaiaPages pager(root);Camera c;c.lookAt({0,0,1});
 for(int n=0;n<200;++n){pager.update(c,720,480);if(pager.page()==0){ok=pager.objects().size()==1&&pager.ids().size()==1&&pager.objects()[0].id=="Gaia DR3 123"&&std::abs(pager.objects()[0].position.z-10)<1e-10;break;}std::this_thread::sleep_for(std::chrono::milliseconds(5));}}
 std::filesystem::remove_all(root);if(!ok)throw std::runtime_error("Gaia streaming test");std::cout<<"Gaia page streaming passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
