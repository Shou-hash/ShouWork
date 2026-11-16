#include "MyGame.h"

int WINAPI WinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPSTR, _In_ int)
{
	// ポインタにするのはポリモーフィズムを使うため
	std::unique_ptr<Framework> game = std::make_unique<MyGame>();
	game->Run();

	return 0;
}
