import collections
import hashlib
import json


def validate_run(stdout_path, stderr_path, expected_trials, expected_records=None):
    """expected_records: records per trial; by default, the m of each trial."""
    records = []
    for line in stderr_path.read_bytes().splitlines():
        if line.startswith(b"APP_JSON "):
            records.append(json.loads(line[len(b"APP_JSON ") :]))
    errors = [row for row in records if row["kind"] == "error"]
    if errors:
        raise ValueError(errors[0]["message"])
    devices = [row for row in records if row["kind"] == "device"]
    trials = [row for row in records if row["kind"] == "trial"]
    if len(devices) != 1 or len(trials) != expected_trials:
        raise ValueError("Missing device metadata or trial records")
    if [row["trial"] for row in trials] != list(range(expected_trials)):
        raise ValueError("Missing or duplicate trial numbers")

    groups, current = {}, None
    for line in stdout_path.read_bytes().splitlines(keepends=True):
        if line.startswith(b"APP_BEGIN "):
            if current is not None:
                raise ValueError("Nested trial marker; output was not drained")
            current = int(line.split()[1])
            if current in groups:
                raise ValueError("Duplicate output trial marker")
            groups[current] = []
        elif line.startswith(b"APP_END "):
            if current != int(line.split()[1]):
                raise ValueError("Mismatched output trial marker")
            current = None
        elif current is None:
            raise ValueError("Unexpected output outside a trial: " + repr(line[:160]))
        else:
            groups[current].append(line)
    if current is not None or sorted(groups) != list(range(expected_trials)):
        raise ValueError("Incomplete output trial markers")
    for row in trials:
        expected = [record.encode("utf-8") for record in row.pop("expected_records")]
        actual = groups[row["trial"]]
        want = row["m"] if expected_records is None else expected_records
        if len(expected) != want or len(actual) != want:
            raise ValueError(
                f"Trial {row['trial']}: expected {want} records, "
                f"reference has {len(expected)}, observed {len(actual)}"
            )
        if collections.Counter(actual) != collections.Counter(expected):
            raise ValueError(f"Trial {row['trial']}: diagnostic text differs or was truncated")
        row["records_sha256"] = hashlib.sha256(b"".join(sorted(actual))).hexdigest()
    return devices[0], trials
