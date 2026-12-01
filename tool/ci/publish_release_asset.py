#!/usr/bin/env python3
"""
Publishes or updates a GitHub Release asset for continuous delivery.

Works seamlessly on both public GitHub and GitHub Enterprise Server (GHES).
Handles:
  1. Fetching existing release by tag (or creating it if missing).
  2. Updating target commitish and body description.
  3. Deleting any existing asset with the same name.
  4. Uploading the new asset via the release's upload_url.
"""

import argparse
import json
import os
import sys
import urllib.error
import urllib.parse
import urllib.request


def make_request(url, method="GET", headers=None, data=None):
    if headers is None:
        headers = {}
    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req) as response:
            body = response.read()
            return response.status, body
    except urllib.error.HTTPError as e:
        body = e.read()
        return e.code, body


def main():
    parser = argparse.ArgumentParser(description="Upload or update a release asset.")
    parser.add_argument("--tag", required=True, help="Release tag name (e.g., continuous)")
    parser.add_argument("--title", required=True, help="Release title")
    parser.add_argument("--platform", default="Windows x64", help="Platform named in the release description")
    parser.add_argument("--file", required=True, help="Path to asset file")
    parser.add_argument("--name", help="Asset name in release (defaults to file basename)")
    parser.add_argument("--sha", default="", help="Commit SHA being published")
    parser.add_argument("--repo", help="Target repository (defaults to GITHUB_REPOSITORY env var)")
    parser.add_argument("--api-url", help="Target GitHub API base URL (defaults to GITHUB_API_URL or https://api.github.com)")
    parser.add_argument("--token", help="GitHub access token (defaults to GITHUB_TOKEN env var)")
    args = parser.parse_args()

    token = args.token or os.environ.get("GITHUB_TOKEN")
    if not token:
        print("ERROR: GitHub token is not provided via --token or GITHUB_TOKEN.", file=sys.stderr)
        sys.exit(1)

    repo = args.repo or os.environ.get("GITHUB_REPOSITORY")
    if not repo:
        print("ERROR: Target repository is not provided via --repo or GITHUB_REPOSITORY.", file=sys.stderr)
        sys.exit(1)

    api_url = (args.api_url or os.environ.get("GITHUB_API_URL", "https://api.github.com")).rstrip("/")
    asset_path = args.file
    if not os.path.isfile(asset_path):
        print(f"ERROR: Asset file not found: {asset_path}", file=sys.stderr)
        sys.exit(1)

    asset_name = args.name or os.path.basename(asset_path)
    asset_size = os.path.getsize(asset_path)

    common_headers = {
        "Authorization": f"Bearer {token}",
        "Accept": "application/vnd.github+json",
        "User-Agent": "Starfish-Release-Publisher",
    }

    body_desc = (
        f"Continuous build for {args.platform}.\n\n"
        f"- Target commit: {args.sha if args.sha else 'latest'}\n"
        f"- Automatically generated and updated upon merge to main.\n"
    )

    print(f"Target repository: {repo}")
    print(f"Release tag:       {args.tag}")
    print(f"Asset file:        {asset_name} ({asset_size} bytes)")

    # 1. Check if release exists for the given tag
    get_release_url = f"{api_url}/repos/{repo}/releases/tags/{urllib.parse.quote(args.tag)}"
    status, resp_data = make_request(get_release_url, headers=common_headers)

    release = None
    if status == 200:
        release = json.loads(resp_data.decode("utf-8"))
        print(f"Found existing release: ID {release.get('id')} ({release.get('name')})")
    elif status == 404:
        print(f"Release '{args.tag}' not found. Creating new release...")
        create_payload = {
            "tag_name": args.tag,
            "name": args.title,
            "body": body_desc,
            "prerelease": True,
        }
        if args.sha:
            create_payload["target_commitish"] = args.sha

        create_release_url = f"{api_url}/repos/{repo}/releases"
        c_status, c_data = make_request(
            create_release_url,
            method="POST",
            headers={**common_headers, "Content-Type": "application/json"},
            data=json.dumps(create_payload).encode("utf-8"),
        )
        if c_status not in (200, 201):
            print(f"ERROR: Failed to create release: HTTP {c_status}: {c_data.decode('utf-8', errors='replace')}", file=sys.stderr)
            sys.exit(1)
        release = json.loads(c_data.decode("utf-8"))
        print(f"Created release: ID {release.get('id')}")
    else:
        print(f"ERROR: Failed to query release: HTTP {status}: {resp_data.decode('utf-8', errors='replace')}", file=sys.stderr)
        sys.exit(1)

    release_id = release["id"]

    # 2. Update existing release metadata (target_commitish, body) if not freshly created
    if status == 200:
        patch_payload = {
            "name": args.title,
            "body": body_desc,
        }
        if args.sha:
            patch_payload["target_commitish"] = args.sha
        patch_url = f"{api_url}/repos/{repo}/releases/{release_id}"
        p_status, p_data = make_request(
            patch_url,
            method="PATCH",
            headers={**common_headers, "Content-Type": "application/json"},
            data=json.dumps(patch_payload).encode("utf-8"),
        )
        if p_status != 200:
            print(f"Warning: Failed to update release metadata: HTTP {p_status}: {p_data.decode('utf-8', errors='replace')}")

    # 3. Check for and remove existing asset with same name
    existing_assets = release.get("assets", [])
    for asset in existing_assets:
        if asset.get("name") == asset_name:
            asset_id = asset["id"]
            print(f"Deleting existing asset '{asset_name}' (ID {asset_id})...")
            del_url = f"{api_url}/repos/{repo}/releases/assets/{asset_id}"
            d_status, d_data = make_request(del_url, method="DELETE", headers=common_headers)
            if d_status not in (200, 204):
                print(f"Warning: Failed to delete old asset: HTTP {d_status}: {d_data.decode('utf-8', errors='replace')}")
            else:
                print("Existing asset deleted successfully.")

    # 4. Upload new asset
    raw_upload_url = release.get("upload_url", "")
    if not raw_upload_url:
        print("ERROR: upload_url not found in release object.", file=sys.stderr)
        sys.exit(1)

    base_upload_url = raw_upload_url.split("{")[0]
    upload_url = f"{base_upload_url}?name={urllib.parse.quote(asset_name)}"
    print(f"Uploading asset to: {upload_url}")

    upload_headers = {
        **common_headers,
        "Content-Type": "application/octet-stream",
        "Content-Length": str(asset_size),
    }

    with open(asset_path, "rb") as f:
        file_bytes = f.read()

    u_status, u_data = make_request(upload_url, method="POST", headers=upload_headers, data=file_bytes)
    if u_status not in (200, 201):
        print(f"ERROR: Failed to upload asset: HTTP {u_status}: {u_data.decode('utf-8', errors='replace')}", file=sys.stderr)
        sys.exit(1)

    uploaded_asset = json.loads(u_data.decode("utf-8"))
    print(f"Successfully uploaded asset: {uploaded_asset.get('name')} (ID {uploaded_asset.get('id')})")


if __name__ == "__main__":
    main()
