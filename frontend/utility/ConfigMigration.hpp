#pragma once

#include <filesystem>
#include <functional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

enum class ConfigMigrationResult { NoSource, Existing, Imported };

// The platform pointer API may append a separator to the config base. Keep
// default Locations values stable without changing independently chosen roots.
inline std::filesystem::path ConfigBaseDirectory(const char *root)
{
	auto base = std::filesystem::u8path(root);
	if (base.has_relative_path() && base.filename().empty()) {
		base = base.parent_path();
	}
	return base;
}

// Browser caches rebuild themselves and can hold tens of thousands of files,
// some of them locked by a running browser helper. Copying them made the
// first-start import slow and fragile (DROBS on a profile with ~26,000 CEF
// cache files), so they are left behind.
inline bool IsDisposableConfigDirectory(const std::filesystem::path &name)
{
	const auto text = name.u8string();
	constexpr std::string_view suffix = "Cache";
	return text == "CacheStorage" ||
	       (text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0);
}

inline void CopyConfigTree(const std::filesystem::path &source, const std::filesystem::path &destination,
			   std::set<std::filesystem::path> &active)
{
	namespace fs = std::filesystem;
	if (fs::is_directory(source)) {
		const auto canonical = fs::canonical(source);
		if (!active.insert(canonical).second) {
			throw std::runtime_error("Configuration contains a directory symlink cycle");
		}
		fs::create_directories(destination);
		for (const auto &entry : fs::directory_iterator(source)) {
			if (entry.is_directory() && IsDisposableConfigDirectory(entry.path().filename())) {
				continue;
			}
			CopyConfigTree(entry.path(), destination / entry.path().filename(), active);
		}
		active.erase(canonical);
	} else if (fs::is_regular_file(source)) {
		std::error_code error;
		fs::copy_file(source, destination, fs::copy_options::overwrite_existing, error);
		if (error) {
			throw std::runtime_error("Unable to copy " + source.u8string() + ": " + error.message());
		}
	} else {
		throw std::runtime_error("Configuration contains a file that cannot be safely copied: " +
					 source.u8string());
	}
}

inline void CopyConfigSnapshot(const std::filesystem::path &source, const std::filesystem::path &destination,
			       std::set<std::filesystem::path> &active)
{
	namespace fs = std::filesystem;
	const auto canonical = fs::canonical(source);
	const auto target = fs::weakly_canonical(destination);
	const auto relative = target.lexically_relative(canonical);
	if (!relative.empty() && *relative.begin() != "..") {
		throw std::runtime_error("Configuration copy destination is inside its source");
	}
	if (fs::is_regular_file(source)) {
		fs::create_directories(destination.parent_path());
	}
	CopyConfigTree(source, destination, active);
}

// The caller holds the frontend migration lock. Overrides pair an original
// settings path with its relative destination inside the independent copy.
inline ConfigMigrationResult
MigrateAppConfig(const std::filesystem::path &source, const std::filesystem::path &destination,
		 const std::vector<std::pair<std::filesystem::path, std::filesystem::path>> &overrides,
		 const std::function<void(const std::filesystem::path &)> &finalize)
{
	namespace fs = std::filesystem;
	if (fs::symlink_status(destination).type() != fs::file_type::not_found) {
		return ConfigMigrationResult::Existing;
	}
	if (!fs::exists(source)) {
		return ConfigMigrationResult::NoSource;
	}
	const auto staging = destination.parent_path() / (destination.filename().string() + ".migration");
	fs::create_directories(destination.parent_path());
	// The caller holds the migration lock, so a staging folder left by an
	// earlier failed or interrupted import is never published: start over.
	fs::remove_all(staging);
	if (!fs::create_directory(staging)) {
		throw std::runtime_error("Unable to create the configuration migration folder");
	}
	struct Cleanup {
		fs::path path;
		~Cleanup()
		{
			std::error_code error;
			fs::remove_all(path, error);
		}
	} cleanup{staging};
	std::set<fs::path> active;
	CopyConfigSnapshot(source, staging, active);
	// Session markers describe the other app, not transferable user settings.
	fs::remove_all(staging / ".sentinel");
	for (const auto &[original, relative] : overrides) {
		if (relative.empty() || relative.is_absolute()) {
			throw std::runtime_error("Configuration override must be a relative settings path");
		}
		for (const auto &part : relative) {
			if (part == "..") {
				throw std::runtime_error("Configuration override escapes the settings directory");
			}
		}
		fs::remove_all(staging / relative);
		if (fs::exists(original)) {
			CopyConfigSnapshot(original, staging / relative, active);
		}
	}
	finalize(staging);
	fs::rename(staging, destination);
	return ConfigMigrationResult::Imported;
}

// Import each selected storage root into its own Rust namespace. The primary
// global config is published last, after its Locations are finalized.
inline ConfigMigrationResult
MigrateAppConfigLocations(const std::filesystem::path &base, const std::vector<std::filesystem::path> &selected,
			  const std::function<void(const std::filesystem::path &)> &finalize,
			  const std::filesystem::path &sourceName = "obs-studio",
			  const std::filesystem::path &destinationName = "obs-studio-rust")
{
	namespace fs = std::filesystem;
	const auto primary = fs::canonical(base);
	std::vector<fs::path> created;
	try {
		return MigrateAppConfig(base / sourceName, base / destinationName, {}, [&](const fs::path &copy) {
			for (const auto &root : selected) {
				if (fs::canonical(root) == primary) {
					continue;
				}
				const auto destination = root / destinationName;
				auto result =
					MigrateAppConfig(root / sourceName, destination, {}, [](const fs::path &) {});
				if (result == ConfigMigrationResult::Imported) {
					created.push_back(destination);
				}
			}
			finalize(copy);
		});
	} catch (...) {
		// Only directories created by this transaction are rolled back.
		// Existing Rust roots and all original settings are untouched.
		for (auto it = created.rbegin(); it != created.rend(); ++it) {
			std::error_code error;
			fs::remove_all(*it, error);
		}
		throw;
	}
}
