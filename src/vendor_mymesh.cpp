// Compiles upstream MeshCore's simple_repeater MyMesh implementation into the
// peter build. MyMesh lives under examples/ in the dependency, which PlatformIO
// does not compile by default. PeterMesh derives from MyMesh.
//
// The include path (-I .../examples/simple_repeater) and the protected-access
// patch to MyMesh.h are provided by scripts/patch_meshcore_mymesh.py.
#include <MyMesh.cpp>
