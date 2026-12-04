import * as process from 'node:process';
import * as os from 'node:os';
import * as fs from 'node:fs';
import * as path from 'node:path';
import { execSync } from 'node:child_process';
import { globSync } from 'glob';

const PYTHON = getPython();
const ROOT_DIR = getRootDir();
const BUILD_DIR = getBuildDir();
const NUM_CORES = getNumCores();
const CLANG_FORMAT_VERSION = 23;
const CLANG_TIDY_VERSION = 23;
// Characters with a special meaning in a regular expression.
const REGEXP_SPECIAL_CHARS = /[.*+?^${}()|[\]\\]/g;

const CLANG_FORMAT_PATHS = [
	'../src/**/*.cpp',
	'../include/**/*.hpp',
	'../test/src/**/*.cpp',
	'../test/include/**/*.hpp',
	'../fuzzer/src/**/*.cpp',
	'../fuzzer/include/**/*.hpp',
	'../mocks/src/**/*.cpp',
	'../mocks/include/**/*.hpp',
];

const CLANG_TIDY_PATHS = [
	'../src/**/*.cpp',
	'../include/**/*.hpp',
	'../test/src/**/*.cpp',
	'../test/include/**/*.hpp',
	'../fuzzer/src/**/*.cpp',
	'../fuzzer/include/**/*.hpp',
	'../mocks/src/**/*.cpp',
	'../mocks/include/**/*.hpp',
];

const task = process.argv.slice(2).join(' ');

void run();

async function run() {
	switch (task) {
		case 'lint': {
			lint();

			break;
		}

		case 'format': {
			format();

			break;
		}

		case 'tidy': {
			tidy({ fix: false, failOnNoFiles: true });

			break;
		}

		case 'tidy:fix': {
			tidy({ fix: true, failOnNoFiles: true });

			break;
		}

		case 'tidy-changes': {
			tidyChanges({ fix: false });

			break;
		}

		case 'tidy-changes:fix': {
			tidyChanges({ fix: true });

			break;
		}

		case 'normalize-compile-commands': {
			normalizeCompileCommands();

			break;
		}

		case 'tidy-review-include': {
			tidyReviewInclude();

			break;
		}

		default: {
			logError('unknown task');

			exitWithError();
		}
	}
}

function lint() {
	logInfo('lint()');

	const clangFormat = getClangToolBinary({
		clangToolName: 'clang-format',
		version: CLANG_FORMAT_VERSION,
		checkRequireVersion: true,
	});

	const clangFormatFiles = globSync(CLANG_FORMAT_PATHS).join(' ');

	executeCmd(`"${clangFormat}" --Werror --dry-run ${clangFormatFiles}`);
}

function format() {
	logInfo('format()');

	const clangFormat = getClangToolBinary({
		clangToolName: 'clang-format',
		version: CLANG_FORMAT_VERSION,
		checkRequireVersion: true,
	});

	const clangFormatFiles = globSync(CLANG_FORMAT_PATHS).join(' ');

	executeCmd(`"${clangFormat}" --Werror -i ${clangFormatFiles}`);
}

function tidy({ fix, failOnNoFiles }) {
	logInfo(`tidy() [fix:${fix}, failOnNoFiles:${failOnNoFiles}]`);

	const clangTidy = getClangToolBinary({
		clangToolName: 'clang-tidy',
		version: CLANG_TIDY_VERSION,
		checkRequireVersion: true,
	});

	const runClangTidy = getClangToolBinary({
		clangToolName: 'run-clang-tidy',
		version: CLANG_TIDY_VERSION,
		// Don't check version because this command does not provide --version
		// option.
		checkRequireVersion: false,
	});

	const clangApplyReplacements = getClangToolBinary({
		clangToolName: 'clang-apply-replacements',
		version: CLANG_TIDY_VERSION,
		checkRequireVersion: true,
	});

	const tidyChecksArg = process.env.MEDIASOUP_TIDY_CHECKS
		? `-checks=-*,${process.env.MEDIASOUP_TIDY_CHECKS}`
		: '';

	const tidyFiles = new Set(
		globSync(CLANG_TIDY_PATHS).map(file => path.resolve(file))
	);
	// Files given in MEDIASOUP_TIDY_FILES are limited to those in
	// `CLANG_TIDY_PATHS`, so a glob such as `**/*.cpp` does not take files in
	// `subprojects/` or `out/`.
	const files = process.env.MEDIASOUP_TIDY_FILES
		? globSync(
				process.env.MEDIASOUP_TIDY_FILES.split(/\s/)
					.filter(Boolean)
					.map(filePath => `../${filePath}`)
			).filter(file => tidyFiles.has(path.resolve(file)))
		: [...tidyFiles];

	if (files.length === 0) {
		if (failOnNoFiles) {
			logError('tidy() | no files found');

			exitWithError();
		}

		logInfo('tidy() | no files found');

		return;
	}

	// `run-clang-tidy` takes each file as a regular expression and analyzes every
	// file of compile_commands.json that matches it anywhere in its path, so each
	// file is passed as a regular expression that only matches its whole
	// absolute path.
	//
	// NOTE: The single quotes keep the shell from removing the backslashes. They
	// would not work in Windows (cmd.exe), which does not matter since clang-tidy
	// only runs in Linux and macOS.
	const runClangTidyFilesArgs = files
		.map(
			file =>
				`'^${fs.realpathSync(file).replace(REGEXP_SPECIAL_CHARS, '\\$&')}$'`
		)
		.join(' ');

	// With MEDIASOUP_TIDY_FILES, report warnings in the requested headers only,
	// not in every worker header that the requested files include.
	const headerFilterArg = process.env.MEDIASOUP_TIDY_FILES
		? `-header-filter='^(${files
				.filter(file => file.endsWith('.hpp'))
				.map(file =>
					fs.realpathSync(file).replace(REGEXP_SPECIAL_CHARS, '\\$&')
				)
				.join('|')})$'`
		: '';

	const fixArg = fix ? '-fix' : '';

	normalizeCompileCommands();

	// Check .clang-tidy config file and fail if some option is invalid/unknown.
	executeCmd(`"${clangTidy}" --verify-config`);

	executeCmd(
		`"${PYTHON}" "${runClangTidy}" -clang-tidy-binary="${clangTidy}" -clang-apply-replacements-binary="${clangApplyReplacements}" -p="${BUILD_DIR}" -j=${NUM_CORES} -quiet -warnings-as-errors='*' ${fixArg} -format ${tidyChecksArg} ${headerFilterArg} ${runClangTidyFilesArgs}`
	);
}

// Run `tidy()` on the files that are new (and not ignored) or modified in the
// local git repository and not committed yet.
function tidyChanges({ fix }) {
	logInfo(`tidyChanges() [fix:${fix}]`);

	// Run git in `worker/` so it gives paths relative to it, which is what
	// MEDIASOUP_TIDY_FILES expects.
	const gitOptions = {
		cwd: path.join(ROOT_DIR, 'worker'),
		encoding: 'utf8',
	};
	let files;

	try {
		// Modified files, staged or not, except those that were deleted.
		const modifiedFiles = execSync(
			'git diff --name-only --relative --diff-filter=d HEAD',
			gitOptions
		);
		// New files that are not ignored.
		const newFiles = execSync(
			'git ls-files --others --exclude-standard',
			gitOptions
		);

		files = `${modifiedFiles}\n${newFiles}`.split('\n').filter(Boolean);
	} catch (error) {
		logError(`tidyChanges() | failed to get changed files: ${error}`);

		exitWithError();
	}

	// An empty MEDIASOUP_TIDY_FILES would make `tidy()` process every file.
	if (files.length === 0) {
		logInfo('tidyChanges() | no new or modified files found');

		return;
	}

	process.env.MEDIASOUP_TIDY_FILES = files.join(' ');

	tidy({ fix, failOnNoFiles: false });
}

function normalizeCompileCommands() {
	logInfo('normalizeCompileCommands()');

	const compileCommandsFile = `${BUILD_DIR}/compile_commands.json`;

	try {
		const commands = JSON.parse(fs.readFileSync(compileCommandsFile, 'utf8'));

		for (const entry of commands) {
			// Make include search paths absolute. Meson emits them relative to the
			// build directory, which makes clang-tidy report header locations with
			// relative paths. Those never match `HeaderFilterRegex` in
			// `worker/.clang-tidy`, and ZedThree/clang-tidy-review fails to open
			// note locations (such as those coming from Catch2 macro expansions)
			// with them (it resolves them against its own working directory).
			// Absolutizing them avoids both.
			if (entry.directory) {
				if (typeof entry.command === 'string') {
					entry.command = normalizeIncludePaths(
						entry.command.split(/\s+/),
						entry.directory
					).join(' ');
				}

				if (Array.isArray(entry.arguments)) {
					entry.arguments = normalizeIncludePaths(
						entry.arguments,
						entry.directory
					);
				}
			}
		}

		addHeaderEntries(commands);

		fs.writeFileSync(compileCommandsFile, JSON.stringify(commands, null, 2));
	} catch (error) {
		logError(
			`normalizeCompileCommands() | failed to clean up compile_commands.json: ${error}`
		);

		exitWithError();
	}
}

function normalizeIncludePaths(tokens, directory) {
	const includeFlags = ['-I', '-isystem', '-iquote', '-idirafter'];
	const result = [];

	for (let i = 0; i < tokens.length; ++i) {
		const token = tokens[i];

		// Attached form, e.g. `-I../../../subprojects/foo`.
		const attachedFlag = includeFlags.find(
			flag => token.startsWith(flag) && token.length > flag.length
		);

		if (attachedFlag) {
			const includePath = token.slice(attachedFlag.length);

			result.push(`${attachedFlag}${path.resolve(directory, includePath)}`);

			continue;
		}

		// Separated form, e.g. `-isystem ../../../subprojects/foo`.
		if (includeFlags.includes(token) && i + 1 < tokens.length) {
			result.push(token, path.resolve(directory, tokens[++i]));

			continue;
		}

		result.push(token);
	}

	return result;
}

// Add an entry for each header, since `run-clang-tidy` only analyzes files that
// have one. It is a copy of the entry of a worker source file, with the header
// compiled as a C++ header.
function addHeaderEntries(commands) {
	const srcDir = fs.realpathSync('../src');
	const sourceEntry = commands.find(entry =>
		path.resolve(entry.directory, entry.file).startsWith(`${srcDir}${path.sep}`)
	);

	if (!sourceEntry) {
		throw new Error('no entry found for a worker source file');
	}

	const existingFiles = new Set(
		commands.map(entry => path.resolve(entry.directory, entry.file))
	);
	const headerFiles = globSync(CLANG_TIDY_PATHS)
		.filter(file => file.endsWith('.hpp'))
		.map(file => fs.realpathSync(file));

	for (const headerFile of headerFiles) {
		if (existingFiles.has(headerFile)) {
			continue;
		}

		const entry = { directory: sourceEntry.directory, file: headerFile };

		if (typeof sourceEntry.command === 'string') {
			entry.command = getHeaderArgs(
				sourceEntry.command.split(/\s+/),
				sourceEntry.file,
				headerFile
			).join(' ');
		}

		if (Array.isArray(sourceEntry.arguments)) {
			entry.arguments = getHeaderArgs(
				sourceEntry.arguments,
				sourceEntry.file,
				headerFile
			);
		}

		commands.push(entry);
	}
}

// Turn the compiler arguments of a source file into those of a header: drop the
// source file and the output and dependency file options, and compile the
// header as a C++ header.
function getHeaderArgs(tokens, sourceFile, headerFile) {
	const flagsWithValue = ['-o', '-MQ', '-MF'];
	const result = [];

	for (let i = 0; i < tokens.length; ++i) {
		const token = tokens[i];

		if (flagsWithValue.includes(token)) {
			++i;

			continue;
		}

		if (token === '-c' || token === '-MD' || token === sourceFile) {
			continue;
		}

		result.push(token);
	}

	result.push('-x', 'c++-header', headerFile);

	return result;
}

// Print `CLANG_TIDY_PATHS` as the `include` input of ZedThree/clang-tidy-review
// in CI. That action matches them with Python's `fnmatch` against paths
// relative to the repository root, and there `*` also matches `/`, so
// `worker/src/*.cpp` matches files at any depth whereas `worker/src/**/*.cpp`
// misses those directly in `worker/src/`. Nothing else is printed to stdout.
function tidyReviewInclude() {
	const patterns = CLANG_TIDY_PATHS.map(pattern =>
		path.relative(ROOT_DIR, path.resolve(pattern)).replaceAll('**/', '')
	);

	// eslint-disable-next-line no-console
	console.log(patterns.join(','));
}

function getClangToolBinary({ clangToolName, version, checkRequireVersion }) {
	logInfo(
		`getClangToolBinary() [clangToolName:${clangToolName}, version:${version}]`
	);

	let clangToolBinary;

	// Try `clangTool-version` first, otherwise try `clangTool`.
	try {
		clangToolBinary = `${clangToolName}-${version}`;

		logInfo(`getClangToolBinary() | trying ${clangToolBinary}...`);

		execSync(`${clangToolBinary} --help`, {
			stdio: ['ignore', 'ignore', 'ignore'],
		});
	} catch (error) {
		clangToolBinary = clangToolName;

		logInfo(`getClangToolBinary() | trying ${clangToolBinary}...`);

		try {
			execSync(`${clangToolBinary} --help`, {
				stdio: ['ignore', 'ignore', 'ignore'],
			});
		} catch {
			logError(`getClangToolBinary() | ${clangToolName} binary not found`);

			exitWithError();
		}
	}

	logInfo(`getClangToolBinary() | using ${clangToolBinary}`);

	if (checkRequireVersion) {
		try {
			checkClangToolVersion(clangToolBinary, version);
		} catch (error) {
			logError(`getClangToolBinary() | failed: ${error.message}`);

			exitWithError();
		}
	}

	const clangToolBinaryAbsolutePath = execSync(`which ${clangToolBinary}`, {
		encoding: 'utf8',
	}).trim();

	return clangToolBinaryAbsolutePath;
}

function checkClangToolVersion(clangToolBinary, requiredVersion) {
	try {
		let version;

		// Run the command and capture the output.
		const output = execSync(`${clangToolBinary} --version`, {
			encoding: 'utf-8',
		});

		// Extract the mayor version number from the output.
		const match = output.match(/version (\d+)/);

		if (match && match[1]) {
			version = parseInt(match[1], 10);
		} else {
			throw new Error(
				`checkClangToolVersion() | unable to parse output of '${clangToolBinary} --version': ${output}`
			);
		}

		if (version === requiredVersion) {
			logInfo(
				`checkClangToolVersion() | ${clangToolBinary} version is the required one (${requiredVersion})`
			);
		} else {
			throw new Error(
				`checkClangToolVersion() | ${clangToolBinary} version (${version}) is not the required one (${requiredVersion})`
			);
		}
	} catch (error) {
		throw new Error(
			`checkClangToolVersion() | failed to check ${clangToolBinary} version: ${error.message}`,
			{ cause: error }
		);
	}
}

function getPython() {
	let python = process.env.PYTHON;

	if (!python) {
		try {
			execSync('python3 --version', { stdio: ['ignore', 'ignore', 'ignore'] });

			python = 'python3';
		} catch (error) {
			python = 'python';
		}
	}

	return python;
}

function getRootDir() {
	return path.resolve(path.join('../../'));
}

function getBuildDir() {
	const workerDir = path.join(ROOT_DIR, 'worker');
	const workerOutDir = process.env.MEDIASOUP_OUT_DIR ?? `${workerDir}/out`;
	const mediasoupBuildtype = process.env.MEDIASOUP_BUILDTYPE ?? 'Release';
	const workerInstallDir =
		process.env.MEDIASOUP_INSTALL_DIR ??
		`${workerOutDir}/${mediasoupBuildtype}`;
	const buildDir = process.env.BUILD_DIR ?? `${workerInstallDir}/build`;

	return buildDir;
}

function getNumCores() {
	return Object.keys(os.cpus()).length;
}

function executeCmd(command) {
	logInfo(`executeCmd(): ${command}`);

	try {
		execSync(command, { stdio: ['ignore', process.stdout, process.stderr] });
	} catch (error) {
		logError('executeCmd() failed');

		exitWithError();
	}
}

function logInfo(message) {
	// eslint-disable-next-line no-console
	console.log(`clang-scripts.mjs \x1b[36m[INFO] [${task}]\x1b[0m`, message);
}

// eslint-disable-next-line no-unused-vars
function logWarn(message) {
	// eslint-disable-next-line no-console
	console.warn(`clang-scripts.mjs \x1b[33m[WARN] [${task}]\x1b[0m`, message);
}

function logError(message) {
	// eslint-disable-next-line no-console
	console.error(`clang-scripts.mjs \x1b[31m[ERROR] [${task}]\x1b[0m`, message);
}

function exitWithError() {
	process.exit(1);
}
