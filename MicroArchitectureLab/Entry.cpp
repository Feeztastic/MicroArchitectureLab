
#include "Entry.h"

static inline uint64_t now_ns() {
	return std::chrono::duration_cast<std::chrono::nanoseconds>(
		std::chrono::steady_clock::now().time_since_epoch())
		.count();
}

struct alignas(64) Node 
{
	uint32_t next;
	uint8_t pad[64 - sizeof(uint32_t)];
};

struct Particle
{
	float x, y, z;
	float vx, vy, vz;
	//float junk[16]; //pad to 32 floats = 128 bytes, 2 cache lines. make it fat on purpose to exaggerate cache effects.
};

void aos_vs_soa_test()
{
	constexpr size_t N = 32ull * 1024ull * 1024ull; //32M particles, this is big, if it has allocation issues, drop to 16M or 8M.

	// aos
	std::vector<Particle> aos(N);
	for (size_t i = 0; i < N; ++i)
	{
		aos[i] = Particle{ float(i % 100), float(i % 200), float(i % 300),
		0.1f, 0.2f, 0.3f
		};
	}

	//soa
	std::vector<float> x(N), y(N), z(N), vx(N), vy(N), vz(N);
	for (size_t i = 0; i < N; ++i)
	{
		x[i] = float(i % 100);
		y[i] = float(i % 200);
		z[i] = float(i % 300);
		vx[i] = 0.1f;
		vy[i] = 0.2f;
		vz[i] = 0.3f;
	}

	//warm up
	volatile float warm = 0;
	for (size_t i = 0; i < N; i += 1024) warm += aos[i].y + y[i];

	//workload a; update positions (touch x,y,z, and vx, vy,vz)
	{
		//Aos
		const uint64_t t0 = now_ns();
		for (size_t i = 0; i < N; ++i)
		{
			aos[i].x += aos[i].vx;
			aos[i].y += aos[i].vy;
			aos[i].z += aos[i].vz;
		}
		const uint64_t t1 = now_ns();
		double ns_per = double(t1 - t0) / double(N);
		std::cout << "Aos Update: " << ns_per << " ns per particle\n";
	}
	{
		//soa
		const uint64_t t0 = now_ns();
		for (size_t i = 0; i < N; ++i)
		{
			x[i] += vx[i];
			y[i] += vy[i];
			z[i] += vz[i];
		}
		const uint64_t t1 = now_ns();
		double ns_per = double(t1 - t0) / double(N);
		std::cout << "SoA update: " << ns_per << " ns per particle\n";
	}

	//workload b: compute average y (touch only y
	{
		//aos, you're dragging vx, yv, vz etc into cache lines anyway
		volatile double sum = 0;
		const uint64_t t0 = now_ns();
		for (size_t i = 0; i < N; ++i) sum += aos[i].y;
		const uint64_t t1 = now_ns();
		double ns_per = double(t1 - t0) / double(N);
		std::cout << "Aos read-y" << ns_per << " ns per particle\n";
		if (sum == 123.0) std::cout << ""; //keep it alive.
	}
	{
		//soa, y is contiguous and dense, should be faster.
		volatile double sum = 0;
		const uint64_t t0 = now_ns();
		for (size_t i = 0; i < N; ++i) sum += y[i];
		const uint64_t t1 = now_ns();
		double ns_per = double(t1 - t0) / double(N);
		std::cout << "SoA read-y" << ns_per << " ns per particle\n";
		if (sum == 123.0) std::cout << "";
	}
}



void pointer_chase_cacheline(size_t nodes, size_t steps = 20'000'000)
{
	std::vector<Node> arr(nodes);
	std::vector<uint32_t> perm(nodes);

	std::iota(perm.begin(), perm.end(), 0u);
	std::mt19937 rng(12345);
	std::shuffle(perm.begin(), perm.end(), rng);

	for (size_t i = 0; i + 1 < nodes; ++i)
		arr[perm[i]].next = perm[i + 1];
	arr[perm[nodes - 1]].next = perm[0];

	volatile uint32_t idx = perm[0];
	for (size_t i = 0; i < 1'000'000; ++i)
	{
		idx = arr[idx].next;
	}

	auto t0 = std::chrono::steady_clock::now();
	for (size_t i = 0; i < steps; ++i)
	{
		idx = arr[idx].next;
	}
	auto t1 = std::chrono::steady_clock::now();

	double ns = std::chrono::duration<double, std::nano>(t1 - t0).count();
	std:: cout << "Cacheline pointer chase: " << (ns / steps)
		<< "ns /access (nodes=" << nodes << ")\n";

	if (idx == 0xFFFFFFFFu) std::cout << "Impossible\n";

}

void pointer_chase_test()
{
	constexpr size_t N = 64ull * 1024ull * 1024ull * 2; //64M floats = 256Mb x 2
	std::vector<uint32_t> next(N);

	//create indices 0..N-1
	for (uint32_t i = 0; i < N; ++i) next[i] = i;

	//shuffle thme to random linked list
	std::mt19937 rng(12345);
	std::shuffle(next.begin(), next.end(), rng);

	//conver permutation to a cycle (each points to next)
	for (uint32_t i = 0; i < N - 1; ++i)
	{
		next[next[i]] = next[i + 1];

	}
	next[next[N - 1]] = next[0];

	volatile uint32_t idx = next[0]; //volatile prevents optimization.

	//warm up
	for (size_t i = 0; i < 1000000; ++i)
	{
		idx = next[idx];
	}

	const size_t steps = 20000000;
	auto t0 = std::chrono::steady_clock::now();

	for (size_t i = 0; i < steps; ++i)
	{
		idx = next[idx];
	}
	auto t1 = std::chrono::steady_clock::now();
	double ns = std::chrono::duration<double, std::nano>(t1 - t0).count();
	std::cout << "\nPointer chase latency: " << (ns / steps) << " ns per access\n";

	if (idx == 123456) std::cout << "Impossible";
}


int main() 
{
	constexpr size_t N = 64ull * 1024ull * 1024ull; //64M floats = 256Mb
	std::vector<float> data(N);

	for (size_t i = 0; i < N; ++i) data[i] = float(i % 100) * 0.5f;

	//warm-up
	volatile float warm = 0;
	for (size_t i = 0; i < N; i += 1) warm += data[i];

	std::cout << "stride,ns_per_access\n";
	for (size_t stride = 1; stride <= 1024; stride *= 2)
	{
		std::vector<uint64_t> runs;

		for (int rep = 0; rep < 7; ++rep)
		{
			volatile float sum = 0; //volatile to prevent optimization
			const uint64_t t0 = now_ns();

			//keep number of accesses constant across strides
			const size_t accesses = 20000000;
			size_t idx = 0;
			for (size_t k = 0; k < accesses; ++k)
			{
				sum += data[idx];
				idx += stride;
				if (idx >= N) idx -= N; //wrap around.
			}

			const uint64_t t1 = now_ns();
			runs.push_back(t1 - t0);

			//print sum so compiler can't 'prove' it is unused.
			if (sum == 123456.0f) std::cerr << "Impossible\n";
		}

		std::sort(runs.begin(), runs.end());
		uint64_t med = runs[runs.size() / 2];
		double ns_per_access = double(med) / 20000000.0;

		std::cout << stride << "," << ns_per_access << "\n";

	}
	pointer_chase_test();
	pointer_chase_cacheline(4'000'000); //4M nodes = 256Mb , should be about 1 cacheline per access, possibly half speed of chase_test due to x 2 at end.
	pointer_chase_cacheline(8'000'000); //8M nodes = 512Mb, should be about 2 cachelines per access, same speed as chase_test.
	pointer_chase_cacheline(16'000'000); //16M nodes = 1Gb, should be about 4 cachelines per access, about 4x slower than chase_test.
	aos_vs_soa_test();
	std::cout << "Done. Press Enter to exit.";
	std::cin.get();
	return 0;
}	