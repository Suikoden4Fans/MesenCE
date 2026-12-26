//Only on Windows, whose C library doesn't have this header. The engine declares functions with these types, but nothing here reads folders.
#pragma once

struct DIR;
struct dirent
{
	char d_name[260];
};
